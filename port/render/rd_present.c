/* rd_present.c: DISPLAY to the output.
 *
 * The PS2 picture: the reduced DISPLAY frame
 * (W x H/2, W the native frame's width: 512 at 4:3) is shown in a centred
 * rectangle of the output of the frame's aspect, each line doubled
 * (field-line doubling, nearest vertically) and filtered bilinearly
 * horizontally.  Two blits:
 *   1. DISPLAY -> lines target (W x H), nearest: exact line doubling;
 *   2. lines target -> the box of the output, bilinear, black outside: the
 *      frame's exact width wExact (rd__frame_wexact; the box's aspect
 *      wExact / 384), the (W - wExact) / 2 columns past it at each side
 *      left out of the source rectangle (less than 8 pixels a side; none
 *      at 4:3 or 48:9).  The same with Full pixel on and off: off, the
 *      game's border is a black mask over that picture at its own scale
 *      (RdSettings.borderMask, rd__border_mask: 2 GS columns at the sides,
 *      the reduction's rows at the top and bottom), where the PS2's
 *      reduction scissor (rd_post.c postReduction) held them black.
 *      The mask is drawn on a cropped frame alone (rd__frame_cropped); at
 *      4:3 and wherever the frame is its exact width (48:9) Full pixel off
 *      is the GS's own DISPLAY, its border the reduction's, as on the PS2.
 * The output is the swapchain backbuffer with a window, or a headless RGBA8
 * texture of RdSettings.outputWidth x outputHeight (tests, the replay tool;
 * none when either is 0).
 *
 * The display options each apply on their own; the preset is only the
 * host's shortcut over them.
 * RdPresentPreset holds the present's filters and its mirror (the
 * interpolation, rd_interp.c, is not one: it presents several times per
 * tick through rd_present with RdSettings.interpolate, each present
 * replaying the frame blended from the retained pair, and this step is the
 * same either way: it shows whatever DISPLAY the replay left):
 *   mirror        step 2 may flip x (the mirror mode is a gameplay
 *                 option, not a display one); flipped when
 *                 rd__mirror_on (rd.h rd_set_mirror, RdSettings.mirror).  Every
 *                 present goes through here, the interpolated ones
 *                 (rd_present) included; UI prims were flipped at replay
 *                 (rd_replay.c mirrorUi) so they read normally
 * The box takes the frame's exact width (the last frame camera's aspect,
 * else the aspect option g_rd.outAspect; 4:3 for a 512-wide frame and a
 * zeroed RdSettings); the frame's width is GsBase.c's native frame
 * (gsFrame), drawn as the game projects it.  With the full-height
 * option DISPLAY's texture has the scene's height (rd__target_scale_of) and
 * step 1 is skipped.
 * The scene resolution needs nothing here: DISPLAY's texture is whatever
 * size rd__apply_display gave it, and both steps sample it normalised.
 * rd__apply_display (below) turns RdSettings into the scales and factors the
 * targets and the replay use.
 * Field parity is not a present-time effect: the PS2 shifts the scene's
 * XYOFFSET by half a line from the field bit (sceGsSetHalfOffset), which
 * rd_frame_flip records into the frame head (RD_TARGET_HALF_Y).
 *
 * The overlay (rd.h rd_set_present_overlay): after step 2, the prims the
 * registered callback gave for this present are drawn on the output in step
 * 2's pass (left open for them and the deferred text; a load-preserving
 * pass of their own under the CRT filter or the effects depth), one 12.4
 * unit a sixteenth of an output pixel, unflipped.  The callback runs before
 * the frame's replay (rd__overlay_collect, from replayFrame) so the textures
 * it touches upload with the frame; only the drawing is here.
 * With no callback registered nothing below step 2 runs, and the output is
 * byte for byte the picture without an overlay.
 *
 * Deferred text (rd.h rd_deferred_text): in the Enhanced preset with a
 * renderer registered, rd__overlay_collect first walks the frame's
 * RDC_OVERLAY_TEXT items and the post passes after them, and has the renderer
 * lay each item out on the output (font.c's overlay mode) in its region; the
 * replay skips the items' glyph quads, and textRecord draws the prims after
 * step 2, before the overlay.  In the Original preset nothing is collected
 * and the quads draw.
 *
 * The blank present (rd.h rd_present_blank): an empty keep frame replayed with
 * s_blank set: rd__overlay_collect gives the overlay the output's context (no
 * CRT grid, no deferred text) and rd__present_record clears the output and
 * draws the overlay on it, without DISPLAY.
 *
 * The CRT filter (rd_crt.c): with RdSettings.crtMode set and a strength above
 * 0, the scene renders at 1x (rd__apply_display), no text is deferred (the
 * rows draw as quads into the scene, as in the Original preset), the
 * overlay's prims are laid out on the filter's source grid and drawn into it,
 * and rd__crt_record draws the box from DISPLAY in place of steps 1 and 2 (no
 * line doubling: the scanlines are DISPLAY's own lines), cropped as step 2
 * crops but to whole GS pixels, in a box of that grid's shape (rd__crt_box;
 * the 4:3 box at 512).  The filter is the
 * present's last pass but for the top layer below.  Off, steps 1 and 2 draw
 * the box.
 *
 * The top layer (rd.h rd_set_present_overlay_top): a second callback collected
 * after the overlay's, always laid out on the output; its prims are drawn on
 * the output under the overlay's without the CRT filter and over the filtered
 * picture with it, so the touch controls stay sharp.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rd_try_rows.h" /* the rc bench's scale rows */
#include "rd_internal.h"
#include "rd_layout_epoch.h"
#include "fpenv_scope.h"
#include "rd_cpu_phase.h"   /* a release candidate's split of the begin */
#include "rd_device_rows.h" /* rd__device_value */
#include "rd_diag_notes.h"  /* the display line once more at the width's first change */
#include "rd_shot_late.h"
#include "rd_submit.h"
#include "rd_fsr1.h"
#include "rd_upscale_temporal.h"
#include "rd_tone.h"
#include "rd_upscale.h"
#include "rd_upscale_capture.h"
#include "rd_fsr3.h"
#include "rd_icon_hold.h"
#include "rd_present_parts.h"
#include "rd_present_scene.h"
#include "rd_turn_fold.h"
#include "rd_turn_all.h"
#include "rd_reduce_window.h" /* the reduction into the window */
#include "rd_tone.h"
#include "rd_sprite_straight.h" /* rd__sstr_blit_pipe: the present by its straight-line entry */
#include "shader_consts.h"

typedef struct RdPresentPreset {
    RdFilter doubleFilter; /* step 1 */
    RdFilter scaleFilter;  /* step 2 */
    int lineDouble;        /* step 1, unless the full-height option is on */
    int mirror;            /* step 2 flips x when the mirror mode is on */
} RdPresentPreset;

#define RD_ASPECT_43 (4.0f / 3.0f)

void rd__present_box(uint32_t outW, uint32_t outH, float aspect, RhiRect *box)
{
    uint32_t h = outH, w;
    if (!(aspect > RD_ASPECT_43 + 1e-4f)) {
        /* 4:3, the Original box (integer arithmetic) */
        w = (outH * 4 + 1) / 3;
        if (w > outW) {
            w = outW;
            h = (outW * 3 + 2) / 4;
        }
    } else {
        w = (uint32_t)((float)outH * aspect + 0.5f);
        if (w > outW) {
            w = outW;
            h = (uint32_t)((float)outW / aspect + 0.5f);
        }
    }
    if (w > outW) {
        w = outW;
    }
    if (h > outH) {
        h = outH;
    }
    box->x = (int32_t)((outW - w) / 2);
    box->y = (int32_t)((outH - h) / 2);
    box->w = w ? w : 1;
    box->h = h ? h : 1;
}

static int32_t roundPx(float v)
{
    return (int32_t)floorf(v + 0.5f);
}

/* one for every preset: the display options apply on their own
 * (rd__apply_display) */
static const RdPresentPreset s_present = {RD_FILTER_NEAREST, RD_FILTER_LINEAR, 1, 1};

static float clampAspect(float a)
{
    if (!(a > RD_ASPECT_43 + 1e-4f)) {
        return RD_ASPECT_43;
    }
    return a > ICO_FRAME_ASPECT_MAX ? ICO_FRAME_ASPECT_MAX : a;
}

/* The exact width of a frame gsW wide for a display aspect: 512 exactly at
 * 512 (4:3: the Original integer box and no crop, whatever the aspect
 * asked), else 384 aspect (512 k) held to gsW. */
static float wexactFor(float aspect)
{
    const uint32_t gw = g_rd.gsW ? g_rd.gsW : ICO_FRAME_BASE_W;
    if (gw == ICO_FRAME_BASE_W) {
        return (float)ICO_FRAME_BASE_W;
    }
    const float we = 384.0f * clampAspect(aspect);
    return we < (float)gw ? we : (float)gw;
}

float rd__frame_wexact(void)
{
    const uint32_t gw = g_rd.gsW ? g_rd.gsW : ICO_FRAME_BASE_W;
    if (gw != ICO_FRAME_BASE_W && g_rd.frameWExact >= (float)ICO_FRAME_BASE_W) {
        return g_rd.frameWExact < (float)gw ? g_rd.frameWExact : (float)gw;
    }
    return wexactFor(g_rd.frameAspect > 0.0f ? g_rd.frameAspect : g_rd.outAspect);
}

bool rd__frame_cropped(void)
{
    const uint32_t gw = g_rd.gsW ? g_rd.gsW : ICO_FRAME_BASE_W;
    return gw != ICO_FRAME_BASE_W && rd__frame_wexact() < (float)gw;
}

/* step 2's box in an outW x outH output: the frame's exact width over its
 * height, wExact / 384 (4:3 exactly at 512), with Full pixel on and off */
static void outputBox(uint32_t outW, uint32_t outH, RhiRect *box)
{
    const float we = rd__frame_wexact();
    rd__present_box(outW, outH, we == (float)ICO_FRAME_BASE_W ? RD_ASPECT_43 : we / 384.0f, box);
}

/* output pixels a GS pixel across in a box boxW wide showing we columns:
 * boxW / we, held to a 1/4096 step when that keeps the box's width
 * (2.8125 = 11520 / 4096 exactly, where boxW / we in float may be a last
 * bit off) */
static double boxScale(uint32_t boxW, float we)
{
    double k = (double)boxW / (double)we;
    const double kq = floor(k * 4096.0 + 0.5) / 4096.0;
    if (floor((double)we * kq + 0.5) == (double)boxW) {
        k = kq;
    }
    return k;
}

bool rd__border_mask(const RhiRect *box, float cols, uint32_t gsH, RhiRect *inner)
{
    *inner = *box;
    /* only where step 2 crops the frame (rd__frame_cropped: 16:9 and the
     * other aspects whose exact width is under gsW), which cuts the game's
     * own border away; at 4:3 and wherever the frame is its exact width
     * (48:9) the replay keeps the reduction's scissor (rd_replay.c
     * borderOpen) and the picture is the GS's own border, the PS2's */
    if (!g_rd.settings.borderMask || g_rd.settings.fullPixel || !(cols > 0.0f) ||
        !rd__frame_cropped()) {
        return false;
    }
    /* the reduction's scissor (rd_post.c postReduction): columns 2 ..
     * W - 3 and rows crop .. H / 2 - 1 - crop of DISPLAY's H / 2 lines, so
     * 2 GS columns at each side and crop / (H / 2) of the box's height at
     * the top and bottom */
    const uint32_t h = gsH ? gsH : 448u;
    const int32_t side = roundPx((float)(2.0 * boxScale(box->w, cols)));
    const int32_t rows = roundPx((float)box->h * 2.0f * (float)rd__reduction_crop(h) / (float)h);
    if (2 * side >= (int32_t)box->w || 2 * rows >= (int32_t)box->h) {
        return false;
    }
    inner->x = box->x + side;
    inner->y = box->y + rows;
    inner->w = box->w - 2u * (uint32_t)side;
    inner->h = box->h - 2u * (uint32_t)rows;
    return true;
}

/* the UI box's left edge and width in a presentation box, exactly: the
 * box's own width unless it is wider than 4:3, else its height's 4:3 */
static void uiBoxF(const RdRect *b, float *left, float *w)
{
    const float bw = (float)b->w, bh = (float)b->h;
    *w = bw < bh * (4.0f / 3.0f) ? bw : bh * (4.0f / 3.0f);
    *left = (float)b->x + (bw - *w) * 0.5f;
}

RdRect rd_ui_box_of(const RdRect *present)
{
    RdRect o = *present;
    /* the 4:3 width of the box's height with rd__present_box's rounding: a
     * box built for 4:3 is its own UI box whatever the rounding */
    const uint64_t w43 = ((uint64_t)present->h * 4u + 1u) / 3u;
    if (present->w > w43) {
        float left, w;
        uiBoxF(present, &left, &w);
        o.w = (uint32_t)(w + 0.5f);
        o.x = (int32_t)floorf(left + 0.5f);
    }
    return o;
}

RdRect rd_ui_box(void)
{
    RhiRect b;
    outputBox(g_rd.settings.outputWidth, g_rd.settings.outputHeight, &b);
    const RdRect p = {b.x, b.y, b.w, b.h};
    return rd_ui_box_of(&p);
}

void rd__ui_box(uint32_t outW, uint32_t outH, RhiRect *box)
{
    outputBox(outW, outH, box);
    const RdRect p = {box->x, box->y, box->w, box->h};
    const RdRect u = rd_ui_box_of(&p);
    *box = (RhiRect){u.x, u.y, u.w, u.h};
}

/* The texels of a source sw wide that step 2 leaves out at each side: the
 * frame's columns past its exact width, (gsW - wExact) / 2 GS pixels at
 * sw / gsW texels each (the CRT filter crops the same columns rounded to
 * whole GS pixels: rd_crt.c rd__crt_grid).  0 at 512 (4:3).  disp:
 * DISPLAY, of which the source is a copy as wide (sw texels); a Full pixel
 * DISPLAY (ox) holds the exact width and its guard texels, which are left
 * out (RD_FULL_PIXEL_GUARD each side, rd__target_scale_of). */
static float sourceCrop(const RdTargetRec *disp, uint32_t sw)
{
    if (disp && disp->ox > 0.0f && disp->tw > 2u * RD_FULL_PIXEL_GUARD) {
        return (float)RD_FULL_PIXEL_GUARD * (float)sw / (float)disp->tw;
    }
    const uint32_t gw = g_rd.gsW ? g_rd.gsW : ICO_FRAME_BASE_W;
    const float we = rd__frame_wexact();
    /* Full pixel (frameCropWe) where DISPLAY is not cropped (no ox:
     * rd__target_scale_of crops a scaled target only): nothing is left out
     * but what a narrower frame than the targets were made for leaves (none
     * in the game: the frame's exact width is the option's aspect's) */
    const float held = g_rd.frameCropWe > 0.0f ? g_rd.frameCropWe : (float)gw;
    if (gw == ICO_FRAME_BASE_W || !(we < held)) {
        return 0.0f;
    }
    return (held - we) * 0.5f * (float)sw / held;
}

/* The frame's words for the display line and rd_log_frame_state: its
 * width gw, its exact width we (cropped below gw, the columns past it left
 * out at present: rd__frame_cropped), and the reduction's border as the
 * replay draws it (rd_replay.c borderOpen; at the exact width its outer two
 * columns a side repeat their neighbours, rd_blur_border.c) */
static void frameWords(char *out, size_t size, uint32_t gw, float we)
{
    const bool cropped = gw != ICO_FRAME_BASE_W && we < (float)gw;
    const RdSettings *st = &g_rd.settings;
    const bool open = st->fullPixel || (st->borderMask && cropped);
    snprintf(out, size, "frame %u GS wide (exact %.2f: %s), border %s", (unsigned)gw, (double)we,
             cropped ? "cropped" : "exact width",
             !open     ? "closed"
             : cropped ? "open (its columns left out at present)"
                       : "open (its outer two columns a side repeat their neighbours)");
}

void rd_log_frame_state(const char *when)
{
    if (!g_rd.inited) {
        return;
    }
    const uint32_t gw = g_rd.gsW ? g_rd.gsW : ICO_FRAME_BASE_W;
    char words[160];
    frameWords(words, sizeof(words), gw, rd__frame_wexact());
    const RdSettings *st = &g_rd.settings;
    rd__log("frame state (%s): output %ux%u (asked %ux%u), scene %gx%g, aspect %.3f, %s, the "
            "outer columns drawn as their neighbours %llu times, repeated on SCENE after the fog "
            "%llu times",
            when ? when : "now", (unsigned)st->outputWidth, (unsigned)st->outputHeight,
            (unsigned)g_rd.pendingSettings.outputWidth, (unsigned)g_rd.pendingSettings.outputHeight,
            (double)g_rd.sceneSx, (double)g_rd.sceneSy, (double)g_rd.outAspect, words,
            (unsigned long long)rd__blur_border_strip_count(),
            (unsigned long long)rd__scene_border_repeat_count());
}

__attribute__((noinline)) static bool applyDisplay(void)
{
    const RdSettings *st = &g_rd.settings;
    /* every option applies whatever the preset; a zeroed
     * RdSettings is the PS2 picture (scale 0 and no size is the GS size
     * unless the Enhanced flag asks for the output's box, below).  The GS
     * size is the native frame's (gsW: GsBase.c gsFrame.w, as wide as the
     * aspect asks), so a scale is the resolution's alone, the same both
     * ways */
    const float aspect = clampAspect(st->aspect);
    /* the output the scene is made for (a window being resized: the size it
     * had when it last settled) */
    uint32_t outW = st->outputWidth, outH = st->outputHeight;
    (void)rd__layout_size(&outW, &outH);
    const float gw = (float)g_rd.gsW, gh = (float)g_rd.gsH;
    float w, h;
    /* the CRT filter shows the PS2's pixels, so the scene
     * renders at 1x while it is on, whatever the resolution asks (which
     * takes effect again with the filter off) */
    const int crtLock = rd__crt_on() && st->sceneScale != 1.0f;
    const float scale = rd__crt_on() ? 1.0f : st->sceneScale;
    /* The window (the Enhanced flag, the "window" resolution, the frame
     * wider than its exact width; Full pixel on or off, which differ in the
     * border mask alone, rd__border_mask): the scene is the box's own pixels, one
     * texel an output pixel, with no frame rounded to whole GS pixels
     * around it and nothing cropped.  The scale is the box's width over the
     * frame's exact width (2.8125 at 1080p 16:9, as 1935 / 688 is) and the
     * scene-class targets hold that exact width alone (cropWe:
     * rd_core.c rd__target_scale_of) */
    float cropWe = 0.0f;
    if (scale > 0.0f) {
        h = gh * scale;
        w = gw * scale;
    } else if (st->sceneWidth && st->sceneHeight) {
        w = (float)st->sceneWidth;
        h = (float)st->sceneHeight;
    } else if (st->preset == RD_PRESET_ENHANCED && outW && outH) {
        /* "window": the presentation box, one texel an output pixel.  Only
         * with the Enhanced flag, so a zeroed RdSettings (the tests', the
         * replay tool's default) stays the GS size; the host sends scale 1
         * for the Original rows.  The box shows the frame's exact width, so
         * the texture is gsW / wExact of the box across (1 at 4:3); the box
         * keeps the PS2's pixel shape (7:6 at 448 lines) */
        RhiRect b;
        rd__present_box(outW, outH, aspect, &b);
        const float we = wexactFor(aspect);
        if (we < gw) {
            /* the frame's width at the box's scale: b.w / we texels a GS
             * pixel (boxScale), so the 4:3 columns are the 4:3 box's */
            w = (float)((double)gw * boxScale(b.w, we));
            cropWe = we;
        } else {
            /* the frame is its exact width (4:3, 48:9): one texel an
             * output pixel, w is the box's width */
            w = (float)b.w;
        }
        h = (float)b.h;
    } else {
        w = gw;
        h = gh;
    }
    /* A temporal upscaler (rd_upscale.h): the size so far is the display's
     * (DISPLAY, DISPLAY_HELD, UPSCALED); the scene-class targets take it
     * over the upscaler's ratio below (sx, sy), with no supersampling or
     * MSAA (rd__aa_mode) and no Downsampling.  Off: nothing changes.
     * Upscaling = FSR 3.1 is one source of it (rd__upscale_follow; its
     * ratio settles below, once the display scale is known) */
    rd__upscale_follow(st, rd__crt_on(), 0.0f);
    const bool temporal = rd__upscale_wanted();
    /* supersampling (RdSettings.antiAlias, rd__aa_mode: never under the
     * Original preset): the scene at 2 or 4 times the Resolution row's
     * size, before the GPU's limit below (and the halving fallback after
     * it, createNamedTargets); the presenter box-reduces DISPLAY back
     * (rd__present_record).  Not under the CRT filter, which shows the
     * PS2's pixels at 1x */
    const int aaMode = rd__aa_mode();
    const float ssaaAsked = rd__crt_on() ? 1.0f : (float)rd__aa_ssaa_factor(aaMode);
    float ssaa = ssaaAsked;
    float perPx = 0.0f; /* the Resolution row's texels an output pixel, 0 unknown */
    /* Downsampling (RdSettings.downsample, issue 149): with a scale or a
     * fixed size (never the "window" resolution, one texel an output pixel
     * already) and no CRT filter (1x), the presenter box-averages DISPLAY
     * to its GS size and presents that as 1x is presented.  The picture
     * the window sees is then the GS grid, so the supersampling is
     * measured against it: perPx is the scale (the smaller axis of a
     * fixed size), 4x + SSAA2 adds nothing, 2x + SSAA4 draws 4x, 1x +
     * SSAA2 draws 2x, and one reduce, the downsample, does both */
    const bool down = st->downsample && !rd__crt_on() && !temporal &&
                      (scale > 0.0f || (st->sceneWidth && st->sceneHeight));
    if (ssaa > 1.0f && down) {
        perPx = scale > 0.0f ? scale : (w / gw < h / gh ? w / gw : h / gh);
        const float need = ceilf(ssaa / perPx - 1e-4f);
        ssaa = need < 1.0f ? 1.0f : (need > ssaa ? ssaa : need);
    } else if (ssaa > 1.0f && outW && outH) {
        /* only as much as the picture lacks: a scene that already has
         * the factor's texels an output pixel both ways is supersampled
         * as it stands (8x at 48:9 on a 3840x2160 display is over 4 texels
         * a pixel each way).  The rule: t = the smaller of the two axes'
         * texels an output pixel (across: the frame's exact width of w over
         * the box's width; down: DISPLAY's rows, h or h / 2 at half
         * height, over the box's height); the factor applied is
         * ceil(factor / t), at least 1 and at most the factor */
        RhiRect b;
        rd__present_box(outW, outH, aspect, &b);
        const float tx = w * (wexactFor(aspect) / gw) / (float)b.w;
        const float ty = (st->fullHeightScene ? h : h * 0.5f) / (float)b.h;
        perPx = tx < ty ? tx : ty;
        if (perPx > 0.0f) {
            const float need = ceilf(ssaa / perPx - 1e-4f);
            ssaa = need < 1.0f ? 1.0f : (need > ssaa ? ssaa : need);
        }
    }
    if (ssaa > 1.0f) {
        w *= ssaa;
        h *= ssaa;
    }
    /* from the GS size up to the GPU's largest render target, both axes scaled
     * together so the shape is kept (16384 where there is no device) */
    float lim = g_rd.hasDevice ? (float)rhi_limits()->maxRenderTargetSize : 16384.0f;
    if (g_rd.hasDevice && rd__device_value(RHI_DC_SCENE_CAP_4096) && lim > 4096.0f) {
        lim = 4096.0f; /* phones share memory with the system: a big scene could
                          get the app killed before the allocation reports failure */
    }
    if (w > lim) {
        h *= lim / w;
        w = lim;
    }
    if (h > lim) {
        w *= lim / h;
        h = lim;
    }
    /* MSAA on a tile-based GPU: the multisampled scene pair (4 + 8 bytes a
     * sample) shares the phone's memory, so the scale halves (both axes, not
     * below the GS size) until the pair fits RD_MSAA_TILER_BUDGET */
    if (g_rd.hasDevice && rd__device_value(RHI_DC_MSAA_BUDGET) && rd_aa_samples(aaMode) > 1u) {
        const double per = 12.0 * (double)rd_aa_samples(aaMode);
        while ((double)w * (double)h * per > (double)RD_MSAA_TILER_BUDGET && w > gw * 1.5f &&
               h > gh * 1.5f) {
            w *= 0.5f;
            h *= 0.5f;
        }
    }
    /* the display scale; the scene's (the render scale) is it, but under a
     * temporal upscaler, which draws the scene at it over its ratio (not
     * below 1x, Auto's step its cap: rd__upscale_render_scale) */
    const float dsx = w / gw < 1.0f ? 1.0f : w / gw;
    const float dsy = h / gh < 1.0f ? 1.0f : h / gh;
    float sx = dsx, sy = dsy;
    /* the rc bench's scale rows (rd_try_rows.h): the scene at a share of its size */
    if (rd__tr_scene_factor() != 1.0f && !temporal) {
        sx = sx * rd__tr_scene_factor() < 1.0f ? 1.0f : sx * rd__tr_scene_factor();
        sy = sy * rd__tr_scene_factor() < 1.0f ? 1.0f : sy * rd__tr_scene_factor();
    }
    if (temporal) {
        rd__upscale_follow(st, rd__crt_on(), dsy); /* FSR 3.1's ratio at this display scale */
        rd__upscale_render_scale(dsx, dsy, rd__upscale_ratio(), st->upscaleRenderCap, &sx, &sy);
    }
    uint8_t filter = st->filterUpgrade <= RD_FILTER_UPGRADE_ANISOTROPIC ? st->filterUpgrade : 0;
    if (g_rd.hasDevice && !rhi_limits()->textureMips) {
        filter = 0;
    }
    const uint8_t full = st->fullHeightScene != 0;
    const uint32_t vs = st->vsync ? 2u : 1u;
    /* compared with what the options asked for last time, not with what the
     * allocation fallback (createNamedTargets) settled on, so an unrelated
     * change does not recreate the targets just to fail the same way again */
    const bool changed = sx != g_rd.sceneReqSx || sy != g_rd.sceneReqSy ||
                         full != g_rd.fullHeight || cropWe != g_rd.frameCropWe ||
                         rd__upscale_split_differs(temporal, dsx, dsy);
    /* one line when what the options give differs from what was in force:
     * this runs on a settings change or a resize (rd_begin_frame's
     * settingsPending) and at init, never per frame */
    /* Upscaling: FSR 1.0 (rd_fsr1.c), never at the "window" resolution (the
     * branch above that takes the box's size) */
    char fsrNote[256];
    const bool windowRes = !(scale > 0.0f) && !(st->sceneWidth && st->sceneHeight) &&
                           st->preset == RD_PRESET_ENHANCED && outW && outH;
    bool fsrChanged = rd__fsr1_apply(st, windowRes, fsrNote, sizeof(fsrNote));
    {
        /* FSR 3.1's words (rd_upscale_temporal.c) follow, when it is asked
         * for; in force, the sizes and the FidelityFX build (rd_fsr3.c; the
         * GPU memory once a context of these sizes was made, else the
         * context's own line at the first picture says it) */
        char detail[144] = "";
        if (temporal && rd__upscale_by_fsr3()) {
            const RdFsr3Stats *fs = rd__fsr3_stats();
            const float fw = cropWe > 0.0f ? cropWe : gw;
            const uint32_t rw = rd__texels(1u, fw * sx);
            const uint32_t rh = rd__texels(g_rd.gsH, sy);
            const uint32_t dw = rd__texels(1u, fw * dsx);
            const uint32_t dh = rd__texels(g_rd.gsH, dsy);
            char mem[48];
            if (fs->made && fs->renderW == rw && fs->renderH == rh && fs->displayW == dw &&
                fs->displayH == dh) {
                snprintf(mem, sizeof(mem), "GPU memory %.1f MB", fs->memoryMb);
            } else {
                snprintf(mem, sizeof(mem), "GPU memory on the context's line");
            }
            snprintf(detail, sizeof(detail), ", render %ux%u -> display %ux%u, FFX %s, %s", rw, rh,
                     dw, dh, fs->version[0] ? fs->version : "3.1.4", mem);
        }
        const size_t used = strlen(fsrNote);
        fsrChanged |= rd__upscale_temporal_apply(st, rd__crt_on(), down, dsy, detail,
                                                 fsrNote + used, sizeof(fsrNote) - used);
    }
    /* the line also once when the frame's width first changes alone
     * (rd_reset_scene: issue 179's log named 512 while its passes were 688
     * wide) */
    static RdWidthNote s_widthNote;
    const bool logging = changed || aspect != g_rd.outAspect || filter != g_rd.filterUpgrade ||
                         vs != g_rd.vsyncApplied || down != g_rd.downsample || fsrChanged;
    if (rd_width_note(&s_widthNote, (uint32_t)gw, logging)) {
        char ssaaNote[96] = "";
        if (ssaaAsked > 1.0f && ssaa > 1.0f && ssaa < ssaaAsked) {
            snprintf(ssaaNote, sizeof(ssaaNote), " (at %gx: the resolution has %.2f texels %s)",
                     (double)ssaa, (double)perPx, down ? "a GS pixel" : "an output pixel");
        } else if (ssaaAsked > 1.0f && !(ssaa > 1.0f)) {
            snprintf(ssaaNote, sizeof(ssaaNote), " (skipped: the resolution has %.2f texels %s)",
                     (double)perPx, down ? "a GS pixel" : "an output pixel");
        }
        /* the scene's texels (SCENE's texture: the frame's exact width
         * alone with Full pixel, rd__target_scale_of) */
        const float sceneW = (cropWe > 0.0f ? cropWe : gw) * sx;
        /* MSAA is asked for here; the fog's self-test settles it later
         * (rd__scene_aa_note) and logs "msaa: off" when the device cannot */
        /* the frame as the options give it (issue 129: a phone whose width
         * is a whole number of GS pixels shows the border's columns) */
        char frameNote[224];
        frameWords(frameNote, sizeof(frameNote), (uint32_t)gw, wexactFor(aspect));
        {
            const size_t at = strlen(frameNote);
            (void)rd_width_note_text(&s_widthNote, logging, frameNote + at, sizeof(frameNote) - at);
        }
        /* under a temporal upscaler the two scales (rd_upscale.h) */
        char upNote[160] = "";
        if (temporal) {
            const float dispW = (cropWe > 0.0f ? cropWe : gw) * dsx;
            snprintf(upNote, sizeof(upNote),
                     " (render scale %gx%g), display %.0fx%.0f (scale %gx%g; upscaler ratio %.2f "
                     "asked, %.2f in force%s)",
                     (double)sx, (double)sy, (double)rd__texels(1u, dispW),
                     (double)rd__texels(g_rd.gsH, dsy), (double)dsx, (double)dsy,
                     (double)rd__upscale_ratio(), (double)(dsy / sy),
                     st->upscaleRenderCap > 0.0f ? ", under Auto's cap" : "");
        }
        rd__log("display: scene %gx%g (%.0fx%.0f)%s%s, aspect %.3f, filter %u, %s height, "
                "full pixel %s, vsync %s%s%s%s%s%s, %s",
                (double)sx, (double)sy, (double)rd__texels(1u, sceneW),
                (double)rd__texels(g_rd.gsH, sy), upNote, crtLock ? " (CRT: 1x)" : "",
                (double)aspect, (unsigned)filter, full ? "full" : "half",
                st->fullPixel ? "on" : "off", st->vsync ? "on" : "off",
                aaMode == RD_AA_OFF ? "" : rd__aa_label(aaMode),
                rd_aa_samples(aaMode) > 1u ? " (asked)" : "", ssaaNote,
                down && (sx > 1.0f || sy > 1.0f) ? ", downsampled to original size" : "", fsrNote,
                frameNote);
    }
    if (changed) {
        g_rd.frameCropWe = cropWe;
        g_rd.sceneReqSx = sx;
        g_rd.sceneReqSy = sy;
        g_rd.sceneSx = sx;
        g_rd.sceneSy = sy;
        g_rd.sceneFellBack = false;
        rd__upscale_split_set(temporal, dsx, dsy);
    }
    g_rd.ssaa = ssaa;
    g_rd.downsample = down;
    g_rd.outAspect = aspect;
    g_rd.filterUpgrade = filter;
    g_rd.fullHeight = full;
    g_rd.vsyncApplied = vs;
    return changed;
}

/* The scales in the game's rounding whichever thread asks: the game's thread
 * applies a change, toward zero, and the host's makes the renderer at the
 * start, to nearest.  1080 / 448 is 2.41071415 in the one and 2.41071439 in
 * the other: the start's checks, pipelines and targets were for a scale play
 * did not have (rd_check_state.h compares to the last bit) */
bool rd__apply_display(void)
{
    const RdSettings *st = &g_rd.settings;
    const uint32_t vsWas = g_rd.vsyncApplied;
    const unsigned long long fp = ico_fpenv_scope_enter();
    const bool changed = applyDisplay();
    ico_fpenv_scope_leave(fp);
    /* vsync: the swapchain's present mode (Vulkan FIFO, else MAILBOX or
     * IMMEDIATE; D3D12 the sync interval) */
    if (vsWas && vsWas != g_rd.vsyncApplied && g_rd.hasDevice &&
        rhi_swapchain_format() != RHI_FMT_UNKNOWN && st->outputWidth && st->outputHeight) {
        rhi_wait_idle();
        rhi_resize_swapchain(st->outputWidth, st->outputHeight, st->vsync != 0);
    }
    return changed;
}

/* rd_display_probe's texture: one texel per point, DISPLAY's format */
static struct {
    RhiTexture tex;
    RhiState state;
    RhiFormat format;
} s_probe;

static RhiTexture s_backbuffer;

static RhiState s_backbufferState;

static RhiFormat s_outFormat;

static uint32_t s_outW, s_outH;

static bool s_window;

/* the swapchain's turn (rd_prerotate.c; rhi_swapchain_rotation): with a
 * window and s_turns, the present draws into s_pic (the window's size and
 * orientation) and turns it into the backbuffer last; headless, a turn is
 * the tests' twin (ICO_VK_FAKE_TRANSFORM), drawn after the picture */
static uint32_t s_turns;
static RhiTexture s_pic;
static RhiState *s_picState;
/* the swapchain image acquired, the texture before the turn not made: the
 * present clears the image and presents it (rd__prerotate_blank), never
 * leaving an acquired image unpresented */
static bool s_turnFailed;
/* this present's box blit drew the turned image itself (rd_turn_fold.h):
 * no turn pass at its end */
static bool s_folded;
/* the overlay and the deferred text drawn into the turned image too
 * (rd_turn_all.h): the quarter turns, 0 every other present */
static uint32_t s_ovTurns;

static bool presentAcquire(void);

/* the texture the present's passes draw into, and its state */
static RhiTexture outTex(void)
{
    return !s_window ? g_rd.presentOut : s_turns ? s_pic : s_backbuffer;
}

static RhiState *outStateOf(void)
{
    return !s_window ? &g_rd.presentOutState : s_turns ? s_picState : &s_backbufferState;
}

/* the present's end: the picture turned into the backbuffer and the
 * backbuffer ready for the display (with a window), or the twin of a turned
 * swapchain drawn (headless, under ICO_VK_FAKE_TRANSFORM) */
static void outFinish(RhiCommandList cl)
{
    if (s_window) {
        if (s_turns && !s_folded) {
            rd__prerotate_record(cl, s_pic, s_picState, s_outW, s_outH, s_backbuffer,
                                 &s_backbufferState, s_outFormat, s_turns);
        }
        rd__transition(cl, s_backbuffer, &s_backbufferState, RHI_STATE_PRESENT);
    } else if (s_turns && !s_folded) {
        rd__prerotate_twin(cl, g_rd.presentOut, &g_rd.presentOutState, s_outW, s_outH, s_turns);
    }
}

bool rd__present_acquire(void)
{
    rd__thread_phase(RD_READ_ACQUIRE); /* the read waits' split (rd_thread.h) */
    rd__room_ahead_take();             /* the display's wait made ahead, or inside (rd_thread.h) */
    rd_cpu_mark_begin(RD_CPU_UB_DISPLAY); /* a release candidate's split of the begin */
    const bool ok = presentAcquire();
    rd__thread_phase(RD_READ_UPLOAD);
    rd_cpu_mark_begin(RD_CPU_UB_ACQUIRE);
    return ok;
}

static bool presentAcquire(void)
{
    rd__submit_drain_acquire(); /* the last picture's present reads what this sets (rd_submit.h) */
    rd_cpu_mark_begin(RD_CPU_UB_DRAIN);
    s_backbuffer = (RhiTexture){0};
    s_window = rhi_swapchain_format() != RHI_FMT_UNKNOWN;
    s_turns = 0;
    s_turnFailed = false;
    /* no box blit of this present has drawn its turned image yet: a blank present
     * (a progress screen) and a failed one never reach the blit, and with the last
     * picture's answer they left the turn out, so a turned swapchain showed its old
     * image and never the screen */
    s_folded = false;
    s_ovTurns = 0;
    rd__prerotate_twin_clear(); /* rd_read_presented reads the twin of this present only */
    if (s_window) {
        s_backbuffer = rhi_acquire_backbuffer();
        if (!s_backbuffer.id) {
            rhi_resize_swapchain(g_rd.settings.outputWidth, g_rd.settings.outputHeight,
                                 g_rd.settings.vsync != 0);
            s_backbuffer = rhi_acquire_backbuffer();
        }
        if (!s_backbuffer.id) {
            return false;
        }
        rd__output_follow_swapchain(); /* the image's own size */
        s_backbufferState = RHI_STATE_UNDEFINED;
        s_outFormat = rhi_swapchain_format();
        s_outW = g_rd.settings.outputWidth;
        s_outH = g_rd.settings.outputHeight;
        /* a swapchain in the surface's turn: the picture at the window's
         * size first (rd_prerotate.c); none made, the image is presented
         * blank (it is the turned size, which no pass here draws at) */
        s_turns = rd__prerotate_turns();
        if (s_turns && !rd__prerotate_target(s_outW, s_outH, s_outFormat, &s_pic, &s_picState)) {
            s_turnFailed = true;
            return true;
        }
        return s_outW && s_outH;
    }
    const uint32_t w = g_rd.settings.outputWidth, h = g_rd.settings.outputHeight;
    if (!w || !h) {
        return false;
    }
    if (!g_rd.presentOut.id || g_rd.presentOutW != w || g_rd.presentOutH != h) {
        if (g_rd.presentOut.id) {
            rhi_destroy_texture(g_rd.presentOut);
        }
        g_rd.presentOut = rhi_create_texture(&(RhiTextureDesc){
            w, h, 1, RHI_FMT_RGBA8_UNORM,
            RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC, "rd present out", 0});
        g_rd.presentOutState = RHI_STATE_UNDEFINED;
        g_rd.presentOutW = w;
        g_rd.presentOutH = h;
    }
    s_outFormat = RHI_FMT_RGBA8_UNORM;
    s_outW = w;
    s_outH = h;
    s_turns = rd__prerotate_turns(); /* the twin's (ICO_VK_FAKE_TRANSFORM), else 0 */
    return g_rd.presentOut.id != 0;
}

/* The source window of a blit that leaves crop texels out at each side of a
 * source sw wide, into a box box_w wide: u0 .. u1 (mirrored: swapped by the
 * caller).  Whole texels (u0 = floor(crop + 1/2), u1 = u0 + box_w, at most
 * half an output pixel of shift) when the scene's density is the box's, so
 * every output pixel is one texel and a linear filter blends nothing: the
 * frame's exact width over the native width is a fraction of a texel at
 * 16:9 (crop 7.5), where the symmetric window puts every pixel centre on a
 * texel boundary.  Otherwise (and at 4:3, crop 0) crop .. sw - crop. */
static bool snapWindow(uint32_t sw, float crop, uint32_t boxW, float *u0, float *u1)
{
    const float c = crop > 0.0f ? crop : 0.0f;
    if (c > 0.0f && fabsf(((float)sw - 2.0f * c) - (float)boxW) < 0.0625f) {
        /* the tie (crop k + 1/2, as at 1920 across 16:9) rounds up whatever
         * the float error of the exact width (7.49997 for 16:9 as a float):
         * the 1/64 is far below the density test's 1/16 */
        *u0 = floorf(c + 0.5f + 1.0f / 64.0f);
        *u1 = *u0 + (float)boxW;
        return true;
    }
    *u0 = c;
    *u1 = (float)sw - c;
    return false;
}

/* the box blit from SCENE (rd_present_scene.c): src is SCENE's texture, sw
 * x sh DISPLAY's texels, blit_scene_ps with the owed DISPLAY's DrawCB words;
 * set by rd__present_record around that one call */
static bool s_blitScene;

/* the box blit drawn turned (rd_turn_fold.h): the quarter turns into the
 * image and the upright picture's size (box and sc are the picture's);
 * set by rd__present_record and rd__present_blit_turned around that one
 * call, 0 every other blit */
static uint32_t s_blitTurns, s_blitPicW, s_blitPicH;

/* src (sw x sh) into box of dst in a pass of its own, crop texels left out
 * at each side of src (sourceCrop; 0: all of it); keepOpen leaves the pass
 * open for the caller to draw more into dst and end it.  sc: the scissor
 * inside the box (the border mask, rd__border_mask: the cleared black
 * stays in the bands, the picture keeps the box's scale), NULL the box.
 * tone: through the colour adjustment (blit_tone_ps, DrawCB.param
 * rd__tone_params; rd_tone.h), only the box blit's own call; the line
 * doubling and rd__present_blit copy */
static void blit(RhiCommandList cl, RhiTexture src, uint32_t sw, uint32_t sh, RhiTexture dst,
                 RhiFormat dstFmt, uint32_t dw, uint32_t dh, RhiLoadOp load, const RhiRect *box,
                 const RhiRect *sc, RdFilter filter, int mirror, float crop, bool keepOpen,
                 bool tone)
{
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = dst;
    p.color[0].load = load;
    p.colorCount = 1;
    p.width = dw;
    p.height = dh;
    rhi_cmd_begin_render_pass(cl, &p);
    /* turned: the viewport and the scissor the box's and sc's in the image
     * (whole pixels, rd__turn_rect), blit_vs turning its source position
     * by aux1.w as the turn pass does */
    const RhiRect vbox =
        s_blitTurns ? rd__turn_rect(s_blitTurns, s_blitPicW, s_blitPicH, *box) : *box;
    const RhiRect vsc = s_blitTurns
                            ? rd__turn_rect(s_blitTurns, s_blitPicW, s_blitPicH, sc ? *sc : *box)
                            : (sc ? *sc : *box);
    RhiViewport vp = {(float)vbox.x, (float)vbox.y, (float)vbox.w, (float)vbox.h, 0.0f, 1.0f};
    rhi_cmd_set_viewport(cl, &vp);
    rhi_cmd_set_scissor(cl, &vsc);
    RdPipeKeyInt k = rd__post_key(RD_VS_BLIT,
                                  s_blitScene ? (uint8_t)rd__present_scene_present_fs()
                                              : (tone ? RD_FS_BLIT_TONE : RD_FS_BLIT),
                                  dstFmt);
    RhiPipeline pipe = rd__get_pipeline(&k);
    if (pipe.id) {
        IcoDrawCB cb;
        memset(&cb, 0, sizeof(cb));
        for (int i = 0; i < 4; i++) {
            cb.col[i] = 0x80; /* modulate by 1.0: identity */
        }
        cb.mode[0] = ICO_DF_TEXTURED | ICO_DF_TCC_RGBA;
        if (s_blitScene) {
            rd__present_scene_cb(&cb, tone); /* SCENE through the reduction's steps */
        }
        if (tone) {
            rd__tone_params(cb.param);
        }
        /* mirrored: the source rectangle right to left (blit_vs interpolates
         * u0 + t (u1 - u0)): u = sw (1 - t), exact at the box's pixel
         * centres when the scale is a power of two.  A crop narrows it by
         * as much at each side (none at 4:3: the same constants) */
        float u0, u1;
        snapWindow(sw, crop, box->w, &u0, &u1);
        cb.uvRect[0] = mirror ? u1 : u0;
        cb.uvRect[2] = mirror ? u0 : u1;
        cb.uvRect[3] = (float)sh;
        cb.tex[0] = (float)sw;
        cb.tex[1] = (float)sh;
        cb.tex[2] = 1.0f / (float)sw;
        cb.tex[3] = 1.0f / (float)sh;
        cb.aux1[3] = s_blitTurns; /* blit_vs: the source read at the turned position */
        if (s_blitScene && rd__present_scene_exact()) {
            /* the reduction into the window: the image's pixel mapped to
             * SCENE's texel (reduce_window_ps; u0 a whole texel there) */
            const RhiRect wb = *box;
            rd__present_scene_window_cb(&cb, s_blitTurns, s_blitTurns ? s_blitPicW : dw,
                                        s_blitTurns ? s_blitPicH : dh, wb, (int32_t)u0,
                                        mirror != 0);
            cb.aux1[3] = s_blitTurns;
        }
        /* the straight-line entry of the present's DrawCB where on
           (rd_sprite_straight.c), else blit_ps or blit_tone_ps */
        RdPipeKeyInt bk = k;
        if (!s_blitScene) {
            pipe = rd__sstr_blit_pipe(&cb, tone, &k, pipe, &bk);
        }
        rd__set_pipeline(cl, pipe, &bk);
        rd__bind_uniform(cl, 0, rd__frame_group(dw, dh, 0.0f, 0.0f));
        rd__bind_uniform(cl, 1, rd__draw_group(&cb));
        const RhiSampler smp = rd__sampler(filter, filter, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
        rhi_cmd_set_bind_group(
            cl, 2, s_blitScene ? rd__present_scene_group(src, smp) : rd__tex_group(src, smp));
        rhi_cmd_draw(cl, 3, 0, 1);
    }
    if (!keepOpen) {
        rhi_cmd_end_render_pass(cl);
    }
}

void rd__present_blit_turned(RhiCommandList cl, RhiTexture src, uint32_t sw, uint32_t sh,
                             RhiTexture dst, RhiFormat fmt, uint32_t w, uint32_t h,
                             const RhiRect *box, const RhiRect *sc, int filter, int mirror,
                             uint32_t turns)
{
    const uint32_t dw = (turns & 1u) ? h : w, dh = (turns & 1u) ? w : h;
    s_blitTurns = turns;
    s_blitPicW = w;
    s_blitPicH = h;
    blit(cl, src, sw, sh, dst, fmt, dw, dh, RHI_LOAD_CLEAR, box, sc, (RdFilter)filter, mirror, 0.0f,
         false, false);
    s_blitTurns = 0;
}

void rd__present_blit(RhiCommandList cl, RhiTexture src, uint32_t sw, uint32_t sh, RhiTexture dst,
                      RhiFormat dstFmt, uint32_t dw, uint32_t dh, RhiLoadOp load,
                      const RhiRect *box, RdFilter filter, int mirror, float crop)
{
    blit(cl, src, sw, sh, dst, dstFmt, dw, dh, load, box, NULL, filter, mirror, crop, false, false);
}

/* ------------------------------------------------------ the supersampling
 * With anti-aliasing on (rd__aa_mode, never under the Original preset) and
 * more than one source texel per output pixel both ways (supersampling
 * makes it 2 or 4 at the window's resolution), step 2's source is first
 * box-averaged into a texture of the box's own size (aa_reduce_ps: the mean
 * over each pixel's footprint on a 1/16-texel grid, rounded half up; exact
 * for the integer ratios), and step 2 then draws that texture into the box
 * one texel a pixel, nearest, mirrored as the box blit is.  The crop (sourceCrop) is
 * taken in the reduce.  Off, or at 1 texel a pixel or fewer, nothing here
 * runs and the box blit samples DISPLAY itself.  Without anti-aliasing the
 * same reduce runs when the scene is scaled and has more texels than the
 * box has pixels on both axes (a resolution above the window's), where the
 * box blit's one bilinear tap would skip texels; never at scale 1 (the
 * Original preset and every 1x present keep the plain blit), and a mixed
 * case (more texels across, fewer down) keeps the plain blit, as the
 * reduce has no bilinear leg.  Downsampling (RdSettings.downsample) runs
 * the same reduce once more, before steps 1 and 2: DISPLAY to its GS size,
 * which is then presented as 1x is (rd__present_record), the window's
 * reduce skipped. */
typedef struct ReduceTex {
    RhiTexture tex;
    RhiState state;
    uint32_t w, h;
} ReduceTex;

static ReduceTex s_reduce, s_down;

/* the last present's reduces (rd__last_present_reduce): src w, h, dst w, h */
static uint32_t s_redDown[4], s_redWin[4];
static bool s_redNoted;

/* the footprint of one of B pixels over an extent of S16 sixteenths
 * (a = S16 / B, b = S16 % B: aa_reduce_ps) */
static void reduceAxis(uint32_t s16, uint32_t b, uint32_t c16, uint32_t out[4])
{
    out[0] = s16 / b;
    out[1] = s16 % b;
    out[2] = b;
    out[3] = c16;
}

/* *src (*sw x *sh, crop texels left out at each side across) box-averaged
 * into t at dw x dh (made, or remade on a change of size, with usage
 * besides a render target's and a sampled texture's); false (nothing
 * recorded) when it cannot run.  On true *src, *sw, *sh are t's */
static bool reduceInto(RhiCommandList cl, ReduceTex *t, const char *name, uint32_t usage,
                       RhiTexture *src, uint32_t *sw, uint32_t *sh, float crop, uint32_t dw,
                       uint32_t dh)
{
    const float c = crop > 0.0f ? crop : 0.0f;
    const float ew = (float)*sw - 2.0f * c;
    if (!t->tex.id || t->w != dw || t->h != dh) {
        if (t->tex.id) {
            rhi_destroy_texture(t->tex);
        }
        t->tex = rhi_create_texture(
            &(RhiTextureDesc){dw, dh, 1, RHI_FMT_RGBA8_UNORM,
                              RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | usage, name, 0});
        t->state = RHI_STATE_UNDEFINED;
        t->w = dw;
        t->h = dh;
    }
    const RdPipeKeyInt k = rd__post_key(RD_VS_BLIT, RD_FS_AA_REDUCE, RHI_FMT_RGBA8_UNORM);
    const RhiPipeline pipe = rd__get_pipeline(&k);
    if (!t->tex.id || !pipe.id) {
        return false;
    }
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    reduceAxis((uint32_t)(ew * 16.0f + 0.5f), dw, (uint32_t)(c * 16.0f + 0.5f), cb.col);
    reduceAxis(*sh * 16u, dh, 0u, cb.blend);
    cb.mode[0] = *sw;
    cb.mode[1] = *sh;
    cb.uvRect[2] = cb.uvRect[3] = 1.0f;
    cb.tex[0] = cb.tex[1] = cb.tex[2] = cb.tex[3] = 1.0f;
    rd__transition(cl, t->tex, &t->state, RHI_STATE_RENDER_TARGET);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = t->tex;
    p.color[0].load = RHI_LOAD_DONT_CARE;
    p.colorCount = 1;
    p.width = dw;
    p.height = dh;
    rhi_cmd_begin_render_pass(cl, &p);
    const RhiViewport vp = {0.0f, 0.0f, (float)dw, (float)dh, 0.0f, 1.0f};
    rhi_cmd_set_viewport(cl, &vp);
    const RhiRect all = {0, 0, dw, dh};
    rhi_cmd_set_scissor(cl, &all);
    rd__set_pipeline(cl, pipe, &k);
    rd__bind_uniform(cl, 0, rd__frame_group(dw, dh, 0.0f, 0.0f));
    rd__bind_uniform(cl, 1, rd__draw_group(&cb));
    rhi_cmd_set_bind_group(cl, 2,
                           rd__tex_group(*src, rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST,
                                                           RD_WRAP_CLAMP, RD_WRAP_CLAMP)));
    rhi_cmd_draw(cl, 3, 0, 1);
    rhi_cmd_end_render_pass(cl);
    rd__transition(cl, t->tex, &t->state, RHI_STATE_SHADER_READ);
    *src = t->tex;
    *sw = dw;
    *sh = dh;
    return true;
}

/* whether the reduce applies to a source sw x sh into box (reduceRecord;
 * the present from SCENE asks it too: rd__present_scene_present_why) */
static bool reduceApplies(uint32_t sw, uint32_t sh, const RhiRect *box, float crop)
{
    if (box->w == 0 || box->h == 0) {
        return false;
    }
    /* without anti-aliasing at scale 1: the plain box blit, byte for byte
     * as before (the Original preset, every 1x present) */
    float dx, dy;
    rd__display_scale(&dx, &dy); /* DISPLAY's (rd_upscale.h): the scene's, but under an upscaler */
    if (rd__aa_mode() == RD_AA_OFF && dx == 1.0f && dy == 1.0f) {
        return false;
    }
    const float ew = (float)sw - 2.0f * (crop > 0.0f ? crop : 0.0f);
    float su0, su1;
    if (snapWindow(sw, crop, box->w, &su0, &su1)) {
        return false; /* a texel a pixel: the box blit's whole-texel window */
    }
    /* one texel a pixel or fewer on an axis: the plain box blit */
    return ew > (float)box->w && (float)sh > (float)box->h;
}

/* the reduce into s_reduce; false (nothing recorded) when it does not apply
 * or cannot run.  On true *src, *sw, *sh are the reduced texture's */
static bool reduceRecord(RhiCommandList cl, RhiTexture *src, uint32_t *sw, uint32_t *sh,
                         const RhiRect *box, float crop)
{
    if (!reduceApplies(*sw, *sh, box, crop)) {
        return false;
    }
    const uint32_t w0 = *sw, h0 = *sh;
    if (!reduceInto(cl, &s_reduce, "rd present reduce", 0u, src, sw, sh, crop, box->w, box->h)) {
        return false;
    }
    s_redWin[0] = w0;
    s_redWin[1] = h0;
    s_redWin[2] = box->w;
    s_redWin[3] = box->h;
    return true;
}

/* Downsampling (RdSettings.downsample in force, g_rd.downsample): DISPLAY
 * (*src, *sw x *sh) box-averaged to its GS size, disp->w x disp->h (twice
 * the rows with the full-height scene, whose 1x DISPLAY has them), into
 * s_down, when DISPLAY has more texels than that on both axes (a scaled
 * DISPLAY is never cropped: no Full pixel guard, ox 0).  The reduce is
 * aa_reduce_ps with no crop: integer, its rounding defined, the same bytes
 * on every backend.  The present after it is 1x's: line doubling, the
 * crop (sourceCrop of the GS width), the border mask and the mirror */
static bool downsampleRecord(RhiCommandList cl, const RdTargetRec *disp, RhiTexture *src,
                             uint32_t *sw, uint32_t *sh)
{
    const uint32_t dw = disp->w, dh = g_rd.fullHeight ? disp->h * 2u : disp->h;
    if (!g_rd.downsample || rd__crt_on() || disp->ox > 0.0f || dw == 0 || dh == 0 ||
        !(*sw > dw && *sh > dh)) {
        return false;
    }
    const uint32_t w0 = *sw, h0 = *sh;
    if (!reduceInto(cl, &s_down, "rd present downsample", RHI_TEX_COPY_SRC, src, sw, sh, 0.0f, dw,
                    dh)) {
        return false;
    }
    s_redDown[0] = w0;
    s_redDown[1] = h0;
    s_redDown[2] = dw;
    s_redDown[3] = dh;
    return true;
}

bool rd__last_present_reduce(uint32_t down[4], uint32_t win[4])
{
    if (!s_redNoted) {
        return false;
    }
    memcpy(down, s_redDown, sizeof(s_redDown));
    memcpy(win, s_redWin, sizeof(s_redWin));
    return true;
}

bool rd__read_present_downsample(void *dst, size_t dstSize, uint32_t *w, uint32_t *h)
{
    if (!g_rd.hasDevice || !s_down.tex.id || s_down.state == RHI_STATE_UNDEFINED) {
        return false;
    }
    if (w) {
        *w = s_down.w;
    }
    if (h) {
        *h = s_down.h;
    }
    return rd__read_rhi_texture(s_down.tex, &s_down.state, s_down.w, s_down.h, dst, dstSize);
}

/* ------------------------------------------------------ the effects depth
 * RdSettings.effectsDepth, with an effects program loaded (depthWanted):
 * step 2 as one pass with two targets, the output
 * and an output-size RHI_FMT_D32F depth buffer cleared to 0.0 (far), drawn
 * by blit_depth_ps: the colour exactly as blit_ps, and SV_Depth the scene's
 * depth at the same normalised source position (SCENE and DISPLAY cover
 * the same GS frame; a mirrored box flips both), read nearest from SCENE's
 * depth as rd_replay.c doFog reads it (rd__sampled_depth: in place, or a
 * copy with g_rd.depthCopy).  Outside the box the
 * clear stays, so the bars read as far.  The point is an effects program
 * hooked into the API (ReShade, vkBasalt): it looks for a depth buffer of
 * the backbuffer's size among the render passes, and the scene's is the
 * scene's size.  The convention is the scene's (gs_z_to_depth): the depth
 * grows with GS Z, near 1 and far 0, so ReShade's
 * RESHADE_DEPTH_INPUT_IS_REVERSED is 1 (docs/RESHADE.md).  The deferred
 * text, the capture and the overlay stay colour-only passes after it; under
 * the CRT filter there is no box blit and no effects depth. */
/* Only for an effects program: the pass runs when the setting is on and
 * rhi_injector_name() names one (ReShade, vkBasalt), never on Android (no
 * effects program hooks the game there); the tests force it (a lavapipe
 * run has no layer). */
static bool s_forceDepth;

void rd__force_effects_depth(bool force)
{
    s_forceDepth = force;
}

static bool depthWanted(void)
{
    if (!g_rd.settings.effectsDepth) {
        return false;
    }
    bool want = s_forceDepth;
#ifndef __ANDROID__
    want = want || rhi_injector_name() != NULL;
#endif
    /* a device that cannot draw into a 32-bit depth buffer alone (a Vulkan
     * 1.0 driver without the attachment bit): off, said once */
    if (want && !rhi_limits()->depth32Attachment) {
        static bool said;
        if (!said) {
            said = true;
            rd__log("present: no effects depth (the device cannot draw to a D32F depth buffer)");
        }
        return false;
    }
    return want;
}

bool rd__effects_depth_wanted(void)
{
    return depthWanted();
}

static struct {
    RhiTexture out; /* the output-size D32F */
    RhiState outState;
    uint32_t outW, outH;
    int failLogged;
    RdDepthCopy copy; /* SCENE's depth with g_rd.depthCopy */
} s_depth;

void rd__effects_depth_free(void)
{
    rd__depth_copy_free(&s_depth.copy);
}

static void depthShutdown(void)
{
    if (s_depth.out.id) {
        rhi_destroy_texture(s_depth.out);
    }
    rd__depth_copy_free(&s_depth.copy);
    memset(&s_depth, 0, sizeof(s_depth));
}

/* step 2 with the effects depth; false (nothing recorded) when it cannot
 * run, and the plain blit draws the box */
static bool depthBlit(RhiCommandList cl, RhiTexture src, uint32_t sw, uint32_t sh, RhiTexture dst,
                      RhiFormat dstFmt, uint32_t dw, uint32_t dh, const RhiRect *box,
                      const RhiRect *sc, RdFilter filter, int mirror, float crop, bool tone)
{
    RdTargetRec *ts = rd__target_rec(RD_TARGET_SCENE + 1);
    if (!ts || !ts->withDepth || !ts->depth.id || ts->depthState == RHI_STATE_UNDEFINED) {
        return false;
    }
    if (!s_depth.out.id || s_depth.outW != dw || s_depth.outH != dh) {
        if (s_depth.out.id) {
            rhi_destroy_texture(s_depth.out);
        }
        /* sampled and copyable, for the program that reads it (and the
         * tests' readback) */
        s_depth.out = rhi_create_texture(&(RhiTextureDesc){
            dw, dh, 1, RHI_FMT_D32F, RHI_TEX_DEPTH_STENCIL | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC,
            "rd effects depth", 0});
        s_depth.outState = RHI_STATE_UNDEFINED;
        s_depth.outW = dw;
        s_depth.outH = dh;
    }
    const RdPipeKeyInt k = rd__present_depth_key(dstFmt, tone);
    const RhiPipeline pipe = rd__get_pipeline(&k);
    if (!s_depth.out.id || !pipe.id) {
        if (!s_depth.failLogged) {
            s_depth.failLogged = 1;
            rd__log("present: no effects depth (%s); the picture is shown without it",
                    pipe.id ? "no depth texture" : "no pipeline");
        }
        return false;
    }
    /* SCENE's depth in place, or its copy (g_rd.depthCopy) */
    const RhiTexture zTex = rd__sampled_depth(cl, ts, &s_depth.copy, "rd effects depth copy");
    if (!zTex.id) {
        return false;
    }
    rd__transition(cl, s_depth.out, &s_depth.outState, RHI_STATE_DEPTH_WRITE);

    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = dst;
    p.color[0].load = RHI_LOAD_CLEAR;
    p.colorCount = 1;
    p.depth.texture = s_depth.out;
    p.depth.depthLoad = RHI_LOAD_CLEAR;
    p.depth.stencilLoad = RHI_LOAD_DONT_CARE;
    p.depth.clearDepth = 0.0f; /* far (GS Z 0): the bars */
    p.width = dw;
    p.height = dh;
    rhi_cmd_begin_render_pass(cl, &p);
    RhiViewport vp = {(float)box->x, (float)box->y, (float)box->w, (float)box->h, 0.0f, 1.0f};
    rhi_cmd_set_viewport(cl, &vp);
    /* blit()'s scissor: the border mask's bands keep the cleared black and
     * the far depth of the bars */
    rhi_cmd_set_scissor(cl, sc ? sc : box);
    /* blit()'s constants, so the colour is blit_ps's bytes (blit_tone_ps's
     * with tone) */
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    for (int i = 0; i < 4; i++) {
        cb.col[i] = 0x80;
    }
    cb.mode[0] = ICO_DF_TEXTURED | ICO_DF_TCC_RGBA;
    if (tone) {
        rd__tone_params(cb.param);
    }
    float u0, u1;
    snapWindow(sw, crop, box->w, &u0, &u1);
    cb.uvRect[0] = mirror ? u1 : u0;
    cb.uvRect[2] = mirror ? u0 : u1;
    cb.uvRect[3] = (float)sh;
    cb.tex[0] = (float)sw;
    cb.tex[1] = (float)sh;
    cb.tex[2] = 1.0f / (float)sw;
    cb.tex[3] = 1.0f / (float)sh;
    RhiBinding b[3];
    memset(b, 0, sizeof(b));
    b[0].slot = 1;
    b[0].type = RHI_BIND_SAMPLED_TEXTURE;
    b[0].texture = src;
    b[1].slot = 1;
    b[1].type = RHI_BIND_SAMPLER;
    b[1].sampler = rd__sampler(filter, filter, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
    b[2].slot = 2;
    b[2].type = RHI_BIND_SAMPLED_TEXTURE;
    b[2].texture = zTex;
    b[2].aspect = RHI_ASPECT_DEPTH;
    const RhiBindGroup g2 = rhi_create_bind_group(&(RhiBindGroupDesc){g_rd.layoutTex, b, 3});
    if (g2.id) {
        rd__set_pipeline(cl, pipe, &k);
        rd__bind_uniform(cl, 0, rd__frame_group(dw, dh, 0.0f, 0.0f));
        rd__bind_uniform(cl, 1, rd__draw_group(&cb));
        rhi_cmd_set_bind_group(cl, 2, g2);
        rhi_cmd_draw(cl, 3, 0, 1);
    }
    rhi_cmd_end_render_pass(cl);
    return g2.id != 0;
}

bool rd__read_present_depth(float *dst, size_t dstSize, uint32_t *w, uint32_t *h)
{
    if (!g_rd.hasDevice || !s_depth.out.id || s_depth.outState == RHI_STATE_UNDEFINED ||
        dstSize < (size_t)s_depth.outW * s_depth.outH * sizeof(float)) {
        return false;
    }
    if (w) {
        *w = s_depth.outW;
    }
    if (h) {
        *h = s_depth.outH;
    }
    if (s_depth.outState != RHI_STATE_COPY_SRC) {
        RhiCommandList cl = rhi_begin_commands();
        if (!cl.id) {
            return false;
        }
        rd__transition(cl, s_depth.out, &s_depth.outState, RHI_STATE_COPY_SRC);
        rhi_end_commands(cl);
        rhi_submit(cl);
    }
    uint32_t pitch = 0;
    if (!rhi_readback_texture(s_depth.out, RHI_ASPECT_DEPTH, dst, dstSize, &pitch)) {
        return false;
    }
    return pitch == s_depth.outW * sizeof(float);
}

/* ------------------------------------------------------------ the overlay */

typedef struct OverlayBatch {
    uint32_t first, count; /* in its OverlayBuf's v */
    uint32_t tex;          /* RdTex id, 0 untextured */
    uint8_t prim, blend;
    RhiRect sc; /* the deferred text's region (the whole output for the overlay's) */
} OverlayBatch;

/* a collect's prims: the vertices and the batches over them */
typedef struct OverlayBuf {
    RdScreenVtx *v;
    uint32_t vCount, vCap;
    OverlayBatch *b;
    uint32_t bCount, bCap;
} OverlayBuf;

/* outside g_rd: the registration outlives rd_shutdown / rd_init (port/ui
 * registers once at start-up; the tests restart rd between checks) */
static struct {
    RdOverlayFn fn;
    void *user;
    RdOverlayFn topFn; /* the top layer, on the output after the CRT filter */
    void *topUser;
    RdDeferredTextFn textFn; /* the deferred text's renderer */
    void *textUser;
    RdOverlayCtx ctx;     /* the main layer's (the deferred text's too) */
    RdOverlayCtx topCtx;  /* the top layer's, always the output */
    OverlayBuf buf;       /* the present's, drawn by the thread that replays it */
    uint32_t textBatches; /* b[0, textBatches) are the deferred text's */
    uint32_t topFirst;    /* b[topFirst, bCount) are the top layer's,
                           * b[textBatches, topFirst) the main layer's */
    int grid;             /* the main layer is on the CRT filter's source grid */
} s_ov;

/* The UI's two layers collected on the game thread for a picture it hands
 * to the render thread (rd__overlay_hand_over; rd_thread.h): the
 * callbacks are UI code that shares port/ui's font state and caches with
 * the game thread's own text, so they run there, between the drain and
 * the post, never while the game thread records.  The picture's replay
 * copies the batches after its deferred text (overlayCollect) instead of
 * calling them; the render thread writes only `have` (taken, or dropped
 * at the job's end), and the game thread collects again only after the
 * next drain. */
static struct {
    bool have; /* collected for the picture posted, not drawn yet */
    bool ok;   /* overlayLayout's answer: something to collect */
    bool film; /* collected for a film's field (rd__overlay_hand_over_film) */
    RdOverlayCtx ctx, topCtx;
    int grid;
    OverlayBuf buf;
    uint32_t topFirst; /* b[0, topFirst) the main layer's, the rest the top layer's */
} s_pre;

/* where rd_overlay_prims puts the calling thread's prims: the buffer of
 * the collect it is inside (s_ov's or s_pre's) and the batch's region;
 * NULL outside one (the prims are dropped) */
static _Thread_local OverlayBuf *t_into;
static _Thread_local RhiRect t_sc;

/* the batches collected for a present, forgotten together */
static void overlayForget(void)
{
    s_ov.buf.vCount = s_ov.buf.bCount = s_ov.textBatches = s_ov.topFirst = 0;
}

/* a present's prims at most (a popup is a few hundred) */
#define RD_OVERLAY_MAX_VERTICES (1u << 20)

void rd_set_present_overlay(RdOverlayFn fn, void *user)
{
    (void)rd_thread_drain(); /* no picture on the render thread draws the batches */
    s_ov.fn = fn;
    s_ov.user = fn ? user : NULL;
    overlayForget();
}

void rd_set_present_overlay_top(RdOverlayFn fn, void *user)
{
    (void)rd_thread_drain();
    s_ov.topFn = fn;
    s_ov.topUser = fn ? user : NULL;
    overlayForget();
}

RdOverlayFn rd_get_present_overlay_top(void **user)
{
    if (user) {
        *user = s_ov.topUser;
    }
    return s_ov.topFn;
}

RdOverlayFn rd_get_present_overlay(void **user)
{
    if (user) {
        *user = s_ov.user;
    }
    return s_ov.fn;
}

/* the present in progress is rd_present_blank's */
static int s_blank;

bool rd_present_blank(void)
{
    if (!g_rd.hasDevice) {
        return false;
    }
    /* lists 11 and 12 of a frame with none: no draw, no target touched */
    static RdFrame empty;
    (void)rd_thread_drain(); /* no picture on the render thread reads s_blank */
    s_blank = 1;
    const bool ok = rd__replay_frame(&empty, 1, true);
    s_blank = 0;
    return ok;
}

bool rd_present_again(void)
{
    const RdFrame *f = rd__last_frame();
    if (!g_rd.hasDevice || rd__video_shown() || f == NULL || !f->closed || rd__layout_stale(f)) {
        return false;
    }
    (void)rd_thread_drain();
    static RdFrame shown; /* lists 11..12 of nothing: DISPLAY again, under the frame's head */
    rd__reshow_head(&shown, f);
    rd__overlay_reshow_text(f);
    const bool ok = rd__replay_frame(&shown, 1, true);
    rd__overlay_reshow_text(NULL);
    return ok;
}

void rd_set_deferred_text_fn(RdDeferredTextFn fn, void *user)
{
    (void)rd_thread_drain();
    s_ov.textFn = fn;
    s_ov.textUser = fn ? user : NULL;
    overlayForget();
}

bool rd_deferred_text_active(void)
{
    return g_rd.deferText;
}

/* one batch of n prims into o, in region sc */
static void bufAppend(OverlayBuf *o, RhiRect sc, uint32_t type, const RdScreenVtx *v, uint32_t n,
                      uint32_t tex, uint32_t blend)
{
    if (!v || n == 0 || type > RD_PRIM_SPRITES || n > RD_OVERLAY_MAX_VERTICES - o->vCount) {
        return;
    }
    if (o->vCount + n > o->vCap) {
        uint32_t cap = o->vCap ? o->vCap : 1024;
        while (cap < o->vCount + n) {
            cap *= 2;
        }
        RdScreenVtx *p = realloc(o->v, (size_t)cap * sizeof(*p));
        if (!p) {
            return;
        }
        o->v = p;
        o->vCap = cap;
    }
    if (o->bCount == o->bCap) {
        const uint32_t cap = o->bCap ? o->bCap * 2 : 64;
        OverlayBatch *p = realloc(o->b, (size_t)cap * sizeof(*p));
        if (!p) {
            return;
        }
        o->b = p;
        o->bCap = cap;
    }
    memcpy(o->v + o->vCount, v, (size_t)n * sizeof(*v));
    OverlayBatch *b = &o->b[o->bCount++];
    b->first = o->vCount;
    b->count = n;
    b->tex = tex;
    b->prim = (uint8_t)type;
    b->blend = (uint8_t)blend;
    b->sc = sc;
    o->vCount += n;
}

void rd_overlay_prims(RdPrim type, const RdScreenVtx *v, uint32_t n, RdTex tex, RdBlend blend)
{
    if (t_into) {
        bufAppend(t_into, t_sc, (uint32_t)type, v, n, tex.id, (uint32_t)blend);
        return;
    }
    /* UI code drawing for the overlay outside a collect on its thread
     * (the font's overlay mode left on, or entered off the callbacks) */
    static unsigned dropped;
    const unsigned k = __atomic_add_fetch(&dropped, 1u, __ATOMIC_RELAXED);
    if (k <= 8 || k % 100 == 0) {
        rd__log("overlay: %u prims given outside a present's overlay collect on %s thread were "
                "dropped (%u times)",
                n, rd_thread_on_render() ? "the render" : "this", k);
    }
}

/* a layer's callback on this thread, its prims into o in region sc */
static void layerCollect(OverlayBuf *o, RhiRect sc, RdOverlayFn fn, const RdOverlayCtx *c,
                         void *user)
{
    OverlayBuf *const into = t_into;
    const RhiRect was = t_sc;
    t_into = o;
    t_sc = sc;
    fn(c, user);
    t_into = into;
    t_sc = was;
}

/* s_pre's batches [from, to) after the present's own (the regions and
 * the bounds as rd_overlay_prims gives them) */
static void preCopy(uint32_t from, uint32_t to)
{
    for (uint32_t i = from; i < to; i++) {
        const OverlayBatch *b = &s_pre.buf.b[i];
        bufAppend(&s_ov.buf, b->sc, b->prim, s_pre.buf.v + b->first, b->count, b->tex, b->blend);
    }
}

/* ---------------------------------------------------------- deferred text
 * The frame's RDC_OVERLAY_TEXT commands are walked in replay order with the
 * state they replay under: an item takes the scissor in force; an op (a post
 * pass recorded after text) changes the items before it as the pass changed
 * the pixels they had been drawn into.  FADE, BRIGHTNESS and the LETTERBOX
 * are lerps of the destination toward a colour, d' = d (1 - k) + C k, affine
 * in d, so a text pixel blended over the scene and then lerped is the lerped
 * scene with the text blended over it in the lerped colour: a lerp item's
 * colour becomes c (1 - k) + C k with its alpha kept, an additive item's (Cs
 * As + Cd) c (1 - k).  The letterbox does that inside its two bands only, so
 * an item is cut into segments by scene line.  KEEP draws DISPLAY over the
 * whole scene without blending: the items before it are gone, as their quads
 * would be.  The REDUCTION's tint scales the colour of either kind (linear;
 * where the GS clamps a tint above 1.0 behind a partly covered pixel, the
 * fold is a little darker).  Then each item is drawn once per segment,
 * clipped to the segment, its scissor and the reduction's border crop (output
 * pixels). */

typedef struct TextSeg {
    float y0, y1; /* scene lines */
    float rgb[3]; /* the shown colour, 0..255 (the GS colour modulated by a white texel) */
} TextSeg;

#define TEXT_SEGS 5

typedef struct TextPending {
    const RdTextItem *it; /* in the frame's payload */
    int32_t sc[4];        /* the scissor, GS pixels inclusive */
    uint32_t gsW, gsH;    /* of the target it was drawn into */
    uint32_t nSeg;
    TextSeg seg[TEXT_SEGS];
} TextPending;

static struct {
    TextPending *p;
    uint32_t n, cap;
    const RdFrame *f;
} s_text;

static float shownOf(uint8_t c)
{
    const float v = (float)c * 255.0f / 128.0f;
    return v > 255.0f ? 255.0f : v;
}

static void textFold(TextSeg *g, float k, const uint8_t rgb[3], int additive)
{
    for (int i = 0; i < 3; i++) {
        g->rgb[i] = g->rgb[i] * (1.0f - k) + (additive ? 0.0f : (float)rgb[i] * k);
    }
}

/* the letterbox: segments split at the band edges, the parts in a band
 * folded toward black */
static void textBands(TextPending *t, float k, uint32_t lines)
{
    static const uint8_t black[3] = {0, 0, 0};
    const float edges[2] = {(float)lines, (float)t->gsH - (float)lines};
    for (int e = 0; e < 2; e++) {
        for (uint32_t i = 0; i < t->nSeg && t->nSeg < TEXT_SEGS; i++) {
            TextSeg *g = &t->seg[i];
            if (g->y0 < edges[e] && edges[e] < g->y1) {
                memmove(&t->seg[i + 2], &t->seg[i + 1], (t->nSeg - i - 1) * sizeof(TextSeg));
                t->seg[i + 1] = *g;
                t->seg[i + 1].y0 = edges[e];
                g->y1 = edges[e];
                t->nSeg++;
                i++;
            }
        }
    }
    for (uint32_t i = 0; i < t->nSeg; i++) {
        TextSeg *g = &t->seg[i];
        if (g->y1 <= edges[0] || g->y0 >= edges[1]) {
            textFold(g, k, black, t->it->additive);
        }
    }
}

static void textWalk(void *user, int list, uint32_t index, const RdCmd *c, const RdStateBlock *st)
{
    (void)user;
    (void)list;
    (void)index;
    if (c->type != RDC_OVERLAY_TEXT) {
        return;
    }
    const RdFrame *f = s_text.f;
    if (c->u[1] > f->payloadSize || c->u[2] > f->payloadSize - c->u[1]) {
        return;
    }
    if (c->b[0] == RD_OTEXT_ITEM) {
        if (c->u[2] != sizeof(RdTextItem)) {
            return;
        }
        if (s_text.n == s_text.cap) {
            const uint32_t cap = s_text.cap ? s_text.cap * 2 : 64;
            TextPending *p = realloc(s_text.p, (size_t)cap * sizeof(*p));
            if (!p) {
                return;
            }
            s_text.p = p;
            s_text.cap = cap;
        }
        TextPending *t = &s_text.p[s_text.n++];
        memset(t, 0, sizeof(*t));
        t->it = (const RdTextItem *)(const void *)(f->payload + c->u[1]);
        memcpy(t->sc, st->scissor, sizeof(t->sc));
        t->gsW = st->gsW ? st->gsW : g_rd.gsW;
        t->gsH = st->gsH ? st->gsH : g_rd.gsH;
        t->nSeg = 1;
        t->seg[0].y0 = -1e9f;
        t->seg[0].y1 = 1e9f;
        for (int i = 0; i < 3; i++) {
            t->seg[0].rgb[i] = shownOf(t->it->rgba[i]);
        }
        return;
    }
    if (c->b[0] != RD_OTEXT_OP || c->u[2] != sizeof(RdTextOp)) {
        return;
    }
    RdTextOp op;
    memcpy(&op, f->payload + c->u[1], sizeof(op));
    switch (c->b[1]) {
    case RD_POST_KEEP:
        s_text.n = 0;
        break;
    case RD_POST_FADE:
    case RD_POST_BRIGHTNESS: {
        const float k = (op.rgba[3] > 128 ? 128.0f : (float)op.rgba[3]) / 128.0f;
        for (uint32_t i = 0; i < s_text.n; i++) {
            for (uint32_t g = 0; g < s_text.p[i].nSeg; g++) {
                textFold(&s_text.p[i].seg[g], k, op.rgba, s_text.p[i].it->additive);
            }
        }
        break;
    }
    case RD_POST_REDUCTION: {
        /* SCENE into DISPLAY modulated by the tint (0x80 = 1.0): linear in
           the destination, so the colour of either kind of item scales */
        for (uint32_t i = 0; i < s_text.n; i++) {
            for (uint32_t g = 0; g < s_text.p[i].nSeg; g++) {
                for (int k = 0; k < 3; k++) {
                    s_text.p[i].seg[g].rgb[k] *= (float)op.rgba[k] / 128.0f;
                }
            }
        }
        break;
    }
    case RD_POST_LETTERBOX: {
        const float k = (op.fix > 128 ? 128.0f : (float)op.fix) / 128.0f;
        for (uint32_t i = 0; i < s_text.n; i++) {
            textBands(&s_text.p[i], k, op.lines);
        }
        break;
    }
    default:
        break;
    }
}

/* the region of segment g of t on the output: its scissor, its lines and
 * the reduction's crop or the border mask (full pixel off), inside the
 * box; false when empty */
static bool textRegion(const TextPending *t, const TextSeg *g, RhiRect *out)
{
    const RdRect *b = &s_ov.ctx.box;
    const RhiRect real = {b->x, b->y, (uint32_t)b->w, (uint32_t)b->h};
    const float bx = (float)real.x, by = (float)real.y, bw = (float)real.w, bh = (float)real.h;
    const float W = (float)t->gsW, H = (float)t->gsH;
    /* the 2D layer's 4:3 box inside the presentation box (rd_ui_box_of's): the
     * frame's centre 512 columns, GS 2048 -+ 256 */
    float left, w43;
    uiBoxF(b, &left, &w43);
    /* the scissor: a side at the target's edge stays at the box's edge,
     * the others move with the UI.  A UI-tagged scissor is in the target's
     * pixels, 512 of which are the UI box (the frame is gsW wide: its centre
     * 512 columns); GS pixel p is (p - (W - 512) / 2) of them */
    const float ox = (W - (float)ICO_FRAME_BASE_W) * 0.5f;
    float x0 = t->sc[0] <= 0 ? bx : left + ((float)t->sc[0] - ox) * w43 / (float)ICO_FRAME_BASE_W;
    float x1 = t->sc[2] >= (int32_t)t->gsW - 1
                   ? bx + bw
                   : left + ((float)(t->sc[2] + 1) - ox) * w43 / (float)ICO_FRAME_BASE_W;
    float y0 = by + (float)t->sc[1] * bh / H;
    float y1 = by + (float)(t->sc[3] + 1) * bh / H;
    /* the reduction's crop (rd_post.c postReduction): 2 pixels left and
     * right of the native frame, 8 lines of DISPLAY's H / 2 top and bottom
     * (2 below 512), which the picture holds black.  With the border mask
     * (Full pixel off in the game on a cropped frame, rd__frame_cropped)
     * that black is the mask's bands at the box's edges, the text clipped
     * to the blit's scissor (rd__border_mask).  With full pixel on the
     * reduction draws the whole frame (rd_replay.c), so there is no black
     * strip to keep the text out of.  Neither (a zeroed RdSettings, or Full pixel off at 4:3 and
     * wherever the frame is its exact width): the reduction's own border in
     * DISPLAY; the box shows the frame's exact width we, (W - we) / 2
     * columns left out at each side (sourceCrop), so what is left of the 2
     * columns is 2 less that, none once the crop passes them */
    RhiRect mask;
    if (rd__border_mask(&real, rd__frame_wexact(), t->gsH, &mask)) {
        x0 = fmaxf(x0, (float)mask.x);
        x1 = fminf(x1, (float)(mask.x + (int32_t)mask.w));
        y0 = fmaxf(y0, (float)mask.y);
        y1 = fminf(y1, (float)(mask.y + (int32_t)mask.h));
    } else if (!g_rd.settings.fullPixel) {
        const float crop = (float)rd__reduction_crop(t->gsH), half = H * 0.5f;
        const float wf = rd__frame_wexact();
        const float we = wf > 0.0f && wf < W ? wf : W;
        const float edge = fmaxf(0.0f, 2.0f - (W - we) * 0.5f);
        x0 = fmaxf(x0, bx + bw * edge / we);
        x1 = fminf(x1, bx + bw * (we - edge) / we);
        y0 = fmaxf(y0, by + bh * crop / half);
        y1 = fminf(y1, by + bh * (half - crop) / half);
    }
    /* the segment */
    y0 = fmaxf(y0, by + g->y0 * bh / H);
    y1 = fminf(y1, by + g->y1 * bh / H);
    int32_t ix0 = roundPx(x0), iy0 = roundPx(y0), ix1 = roundPx(x1), iy1 = roundPx(y1);
    ix0 = ix0 < 0 ? 0 : ix0;
    iy0 = iy0 < 0 ? 0 : iy0;
    ix1 = ix1 > (int32_t)s_ov.ctx.outW ? (int32_t)s_ov.ctx.outW : ix1;
    iy1 = iy1 > (int32_t)s_ov.ctx.outH ? (int32_t)s_ov.ctx.outH : iy1;
    if (ix1 <= ix0 || iy1 <= iy0) {
        return false;
    }
    *out = (RhiRect){ix0, iy0, (uint32_t)(ix1 - ix0), (uint32_t)(iy1 - iy0)};
    return true;
}

/* rd_reshow.c: a re-shown present has no frame to walk; the text is laid out
 * from the frame it shows again */
static const RdFrame *s_reshowText;

void rd__overlay_reshow_text(const RdFrame *f)
{
    s_reshowText = f;
}

static void textCollect(const RdFrame *f, int keep)
{
    s_text.n = 0;
    s_text.f = NULL;
    /* no item, nothing to walk for: most presents (rd_deferred_text counts
     * them; an interpolated frame adds prev's it inserts, rd__load_frame
     * counts a dump's) */
    if (!f->textItems) {
        return;
    }
    s_text.f = f;
    RdStateBlock st = f->startState;
    rd__walk(f, keep, &st, textWalk, NULL);
    for (uint32_t i = 0; i < s_text.n; i++) {
        const TextPending *t = &s_text.p[i];
        if (t->it->rgba[3] == 0 || !t->it->utf8[0]) {
            continue;
        }
        for (uint32_t g = 0; g < t->nSeg; g++) {
            RhiRect r;
            if (!textRegion(t, &t->seg[g], &r)) {
                continue;
            }
            RdTextItem it = *t->it;
            it.utf8[RD_TEXT_BYTES - 1] = '\0';
            for (int k = 0; k < 3; k++) {
                const float c = t->seg[g].rgb[k] * 128.0f / 255.0f;
                it.rgba[k] = (uint8_t)(c >= 255.0f ? 255 : (c <= 0.0f ? 0 : (int)(c + 0.5f)));
            }
            if (it.additive && !(it.rgba[0] | it.rgba[1] | it.rgba[2])) {
                continue; /* adds nothing */
            }
            OverlayBuf *const into = t_into;
            const RhiRect was = t_sc;
            t_into = &s_ov.buf;
            t_sc = r;
            s_ov.textFn(&s_ov.ctx, &it, s_ov.textUser);
            t_into = into;
            t_sc = was;
        }
    }
    s_text.n = 0;
    s_text.f = NULL;
}

/* The overlay's layout for a game frame (filmBox NULL) or for a film's
 * present (the film's 4:3 box on the output, no CRT grid): the main
 * layer's context c, the top layer's t and whether the main layer is on
 * the CRT filter's grid; false when nothing is collected (no layer or
 * text registered, no output).  It reads g_rd.settings, the CRT grid,
 * the frame's exact width and s_blank: the game thread's between
 * pictures, and as it posted them during one (texLock) */
static bool overlayLayout(const RhiRect *filmBox, RdOverlayCtx *c, RdOverlayCtx *t, int *grid)
{
    uint32_t w = g_rd.settings.outputWidth, h = g_rd.settings.outputHeight;
    const uint32_t outW = w, outH = h;
    *grid = 0;
    if ((!s_ov.fn && !s_ov.textFn && !s_ov.topFn) || !w || !h) {
        return false;
    }
    /* the output and box rd__present_record will use: both come from
     * g_rd.settings.  One case changes them after this: on the present
     * where rd__output_follow_swapchain takes a rebuilt swapchain's size
     * (after the acquire, later in the replay), the overlay is laid out for
     * the old size for that one frame and follows from the next */
    const RdPresentPreset *pr = &s_present;
    RhiRect box;
    if (filmBox) {
        box = *filmBox;
    } else {
        outputBox(w, h, &box);
    }
    const RhiRect outBox = box;
    /* under the CRT filter the overlay is part of the
     * picture: its context is the filter's source grid at the frame's
     * lines (the 1x frame the game's own UI is drawn in), the box all of
     * it, and rd__crt_record draws the prims into that grid */
    if (rd__crt_on() && !s_blank && !filmBox) {
        uint32_t vw, vh;
        rd__crt_grid(&vw, &vh);
        w = vw;
        h = g_rd.gsH ? g_rd.gsH : 2 * vh;
        box = (RhiRect){0, 0, w, h};
        *grid = 1;
    }
    c->outW = w;
    c->outH = h;
    c->box = (RdRect){box.x, box.y, box.w, box.h};
    c->boxScale = (float)box.h / 448.0f;
    c->mirror = pr->mirror && rd__mirror_on();
    /* the top layer (the touch controls) is laid out on the output in
     * every mode, never on the grid: overlayRecord draws it on the output
     * after the CRT filter, so it stays sharp */
    t->outW = outW;
    t->outH = outH;
    t->box = (RdRect){outBox.x, outBox.y, outBox.w, outBox.h};
    t->boxScale = (float)outBox.h / 448.0f;
    t->mirror = c->mirror;
    return true;
}

/* the two layers' callbacks into o with the contexts c and t: the main
 * layer's batches, then the top layer's from *topFirst */
static void layersCollect(OverlayBuf *o, const RdOverlayCtx *c, const RdOverlayCtx *t,
                          uint32_t *topFirst)
{
    if (s_ov.fn) {
        layerCollect(o, (RhiRect){0, 0, c->outW, c->outH}, s_ov.fn, c, s_ov.user);
    }
    *topFirst = o->bCount;
    if (s_ov.topFn) {
        layerCollect(o, (RhiRect){0, 0, t->outW, t->outH}, s_ov.topFn, t, s_ov.topUser);
    }
}

void rd__overlay_hand_over(void)
{
    if (s_pre.have) {
        return; /* this picture's already: a refused post run here */
    }
    s_pre.have = true;
    s_pre.film = false;
    s_pre.buf.vCount = s_pre.buf.bCount = s_pre.topFirst = 0;
    s_pre.ok = overlayLayout(NULL, &s_pre.ctx, &s_pre.topCtx, &s_pre.grid);
    if (s_pre.ok) {
        layersCollect(&s_pre.buf, &s_pre.ctx, &s_pre.topCtx, &s_pre.topFirst);
    }
}

void rd__overlay_hand_over_film(const RhiRect *box)
{
    s_pre.have = true;
    s_pre.film = true;
    s_pre.buf.vCount = s_pre.buf.bCount = s_pre.topFirst = 0;
    s_pre.ok = overlayLayout(box, &s_pre.ctx, &s_pre.topCtx, &s_pre.grid);
    if (s_pre.ok) {
        layersCollect(&s_pre.buf, &s_pre.ctx, &s_pre.topCtx, &s_pre.topFirst);
    }
}

void rd__overlay_hand_over_drop(void)
{
    s_pre.have = false;
}

/* rd__overlay_collect for a game frame (filmBox NULL) or for a film's
 * present (rd__overlay_collect_film: no CRT grid, no deferred text); a
 * game frame the game thread handed over takes the layers it collected
 * (s_pre), and so does a film's field handed over (rd_video.c's late
 * fields) */
static void overlayCollect(const RdFrame *f, int keep, const RhiRect *filmBox)
{
    overlayForget();
    s_ov.grid = 0;
    g_rd.deferText = false;
    const bool pre = s_pre.have && s_pre.film == (filmBox != NULL);
    if (pre) {
        s_pre.have = false;
        if (!s_pre.ok) {
            return;
        }
        s_ov.ctx = s_pre.ctx;
        s_ov.topCtx = s_pre.topCtx;
        s_ov.grid = s_pre.grid;
    } else if (!overlayLayout(filmBox, &s_ov.ctx, &s_ov.topCtx, &s_ov.grid)) {
        return;
    }
    /* the deferred text first, so the overlay draws above it; none under
     * the CRT filter (the rows draw as quads into the scene, as in the
     * Original preset, and go through the filter) */
    if (s_ov.textFn && f && !filmBox && g_rd.settings.preset == RD_PRESET_ENHANCED && !s_ov.grid &&
        !s_blank) {
        g_rd.deferText = true;
        textCollect(s_reshowText ? s_reshowText : f, s_reshowText ? 0 : keep);
    }
    s_ov.textBatches = s_ov.buf.bCount;
    if (pre) {
        preCopy(0, s_pre.topFirst);
        s_ov.topFirst = s_ov.buf.bCount;
        preCopy(s_pre.topFirst, s_pre.buf.bCount);
    } else {
        uint32_t top = 0;
        layersCollect(&s_ov.buf, &s_ov.ctx, &s_ov.topCtx, &top);
        s_ov.topFirst = top;
    }
}

void rd__overlay_collect(const RdFrame *f, int keep)
{
    overlayCollect(f, keep, NULL);
}

void rd__overlay_collect_film(const RhiRect *box)
{
    overlayCollect(NULL, 0, box);
}

void rd__overlay_each_texture(void (*fn)(uint32_t tex))
{
    for (uint32_t i = 0; i < s_ov.buf.bCount; i++) {
        fn(s_ov.buf.b[i].tex);
    }
}

uint64_t rd__overlay_ring_bytes(void)
{
    if (!s_ov.buf.bCount) {
        return 0;
    }
    const uint64_t align = rhi_limits()->uniformAlign;
    /* a FrameCB a pass (three at most: the deferred text, the main layer
     * or the CRT filter's two grid passes, the top layer), a
     * DrawCB and the expanded vertices (sprites and points give 6 a prim's
     * 2 or 1) a batch */
    uint64_t total = 3 * ((uint64_t)sizeof(IcoFrameCB) + 2 * align);
    total += (uint64_t)s_ov.buf.bCount * (sizeof(IcoDrawCB) + 2 * align + 16);
    total += (uint64_t)s_ov.buf.vCount * 6 * sizeof(IcoSpriteVertex);
    return total;
}

/* a region of a layer's own frame (ow x oh) scaled into dst, rounded
 * outwards */
static RhiRect scaleRect(RhiRect r, const RhiRect *dst, uint64_t ow, uint64_t oh)
{
    if (r.x < 0) {
        r.w = (uint32_t)-r.x < r.w ? r.w + (uint32_t)r.x : 0;
        r.x = 0;
    }
    if (r.y < 0) {
        r.h = (uint32_t)-r.y < r.h ? r.h + (uint32_t)r.y : 0;
        r.y = 0;
    }
    const uint32_t x0 = (uint32_t)((uint64_t)r.x * dst->w / ow);
    const uint32_t y0 = (uint32_t)((uint64_t)r.y * dst->h / oh);
    uint32_t x1 = (uint32_t)((((uint64_t)r.x + r.w) * dst->w + ow - 1) / ow);
    uint32_t y1 = (uint32_t)((((uint64_t)r.y + r.h) * dst->h + oh - 1) / oh);
    x1 = x1 > dst->w ? dst->w : x1;
    y1 = y1 > dst->h ? dst->h : y1;
    x1 = x1 < x0 ? x0 : x1;
    y1 = y1 < y0 ? y0 : y1;
    return (RhiRect){dst->x + (int32_t)x0, dst->y + (int32_t)y0, x1 - x0, y1 - y0};
}

/* batches [from, to), laid out on c's frame, in one load-preserving pass
 * on out (fmt, tw x th: the output, or the CRT filter's grid layer).  dst
 * NULL: c's frame is out's, 1:1; else it is scaled into dst of out (the
 * grid-mode overlay on the output when the CRT pass could not draw it, see
 * overlayRecord).  inPass: a pass on out is already open (the box blit's,
 * rd__present_record); the batches draw into it and leave it open, with the
 * viewport, scissor and FrameCB set here all the same */
static void drawBatchesAt(RhiCommandList cl, RhiTexture out, RhiFormat fmt, uint32_t tw,
                          uint32_t th, const RdOverlayCtx *c, const RhiRect *dst, uint32_t from,
                          uint32_t to, bool inPass)
{
    const uint32_t ow = c->outW, oh = c->outH;
    if (from >= to || !ow || !oh || (!dst && (ow != tw || oh != th)) ||
        (dst && (!dst->w || !dst->h))) {
        return;
    }
    /* drawn into the turned image (rd_turn_all.h): its size, the viewport,
     * the scissors and FrameCB the image's, each vertex turned */
    const uint32_t q = dst ? 0u : s_ovTurns;
    const uint32_t iw = (q & 1u) ? oh : ow, ih = (q & 1u) ? ow : oh;
    if (!inPass) {
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = out;
        p.color[0].load = RHI_LOAD_LOAD;
        p.colorCount = 1;
        p.width = q ? iw : tw;
        p.height = q ? ih : th;
        rhi_cmd_begin_render_pass(cl, &p);
    }
    const RhiRect all = {0, 0, ow, oh};
    const RhiRect area = dst ? *dst : (RhiRect){0, 0, iw, ih};
    RhiViewport vp = {(float)area.x, (float)area.y, (float)area.w, (float)area.h, 0.0f, 1.0f};
    rhi_cmd_set_viewport(cl, &vp);
    RhiRect cur = all;
    const RhiRect curT = rd__turn_rect(q, ow, oh, cur);
    rhi_cmd_set_scissor(cl, dst ? &area : &curT);
    /* sprite_ui_vs: x / 16 - origin + g_origin.zw = x / 16, so 12.4 output
     * pixels land 1:1 with integers on pixel edges (rd.h rd_overlay_prims);
     * turned, moved by the fill rule's nudge (rd__turn_all_frame: a sprite
     * edge's tie on the side the turn pass shows) */
    const RdUniform frame = rd__turn_all_frame(q, iw, ih);
    rd__turn_all_overlay_set(q, ow, oh);
    for (uint32_t i = from; i < to; i++) {
        const OverlayBatch *b = &s_ov.buf.b[i];
        /* the deferred text's batches carry their regions */
        if (memcmp(&b->sc, &cur, sizeof(cur)) != 0) {
            cur = b->sc;
            if (dst) {
                const RhiRect sc = scaleRect(cur, dst, ow, oh);
                rhi_cmd_set_scissor(cl, &sc);
            } else {
                const RhiRect sc = rd__turn_rect(q, ow, oh, cur);
                rhi_cmd_set_scissor(cl, &sc);
            }
        }
        rd__overlay_draw(cl, fmt, frame, b->prim, s_ov.buf.v + b->first, b->count, b->tex,
                         b->blend);
    }
    rd__turn_all_overlay_set(0, 0, 0);
    if (!inPass) {
        rhi_cmd_end_render_pass(cl);
    }
}

static void drawBatches(RhiCommandList cl, RhiTexture out, RhiFormat fmt, uint32_t ow, uint32_t oh,
                        const RdOverlayCtx *c, uint32_t from, uint32_t to, bool inPass)
{
    drawBatchesAt(cl, out, fmt, ow, oh, c, NULL, from, to, inPass);
}

/* the deferred text, at the insertion point (inPass as for
 * drawBatchesAt) */
static void textRecord(RhiCommandList cl, RhiTexture out, bool inPass)
{
    if (!s_ov.grid) {
        drawBatches(cl, out, s_outFormat, s_outW, s_outH, &s_ov.ctx, 0, s_ov.textBatches, inPass);
    }
}

/* the overlay on the output.  The main layer: under the CRT filter it was
 * drawn into the filter's grid (inPicture), and this only forgets it; a
 * grid-mode main layer the filter did not draw (rd__crt_record failed, or the
 * capture's pass left it out and the second pass failed) is drawn on the
 * output, its grid frame scaled into box, so the popups do not vanish.  The
 * top layer is always on the output: under the main layer when that is on the
 * output too (the touch controls under the HUD and the popups), over the
 * filtered picture when the main layer is in the grid.  inPass as for
 * drawBatchesAt */
static void overlayRecord(RhiCommandList cl, RhiTexture out, const RhiRect *box, bool inPicture,
                          bool inPass)
{
    if (!s_ov.grid) {
        drawBatches(cl, out, s_outFormat, s_outW, s_outH, &s_ov.topCtx, s_ov.topFirst,
                    s_ov.buf.bCount, inPass);
        drawBatches(cl, out, s_outFormat, s_outW, s_outH, &s_ov.ctx, s_ov.textBatches,
                    s_ov.topFirst, inPass);
    } else {
        if (!inPicture) {
            drawBatchesAt(cl, out, s_outFormat, s_outW, s_outH, &s_ov.ctx, box, s_ov.textBatches,
                          s_ov.topFirst, inPass);
        }
        drawBatches(cl, out, s_outFormat, s_outW, s_outH, &s_ov.topCtx, s_ov.topFirst,
                    s_ov.buf.bCount, inPass);
    }
    overlayForget();
    s_ov.grid = 0;
}

/* the film's overlay, in a pass of its own on out (RENDER_TARGET, fmt,
 * w x h): the touch controls over the HUD and the popups, as overlayRecord
 * stacks them on a game frame */
void rd__overlay_film_record(RhiCommandList cl, RhiTexture out, RhiFormat fmt, uint32_t w,
                             uint32_t h)
{
    drawBatches(cl, out, fmt, w, h, &s_ov.topCtx, s_ov.topFirst, s_ov.buf.bCount, false);
    drawBatches(cl, out, fmt, w, h, &s_ov.ctx, s_ov.textBatches, s_ov.topFirst, false);
    overlayForget();
    s_ov.grid = 0;
}

bool rd__overlay_grid_pending(void)
{
    return s_ov.grid && s_ov.topFirst > s_ov.textBatches;
}

void rd__overlay_grid_draw(RhiCommandList cl, RhiTexture t, RhiFormat fmt, uint32_t w, uint32_t h)
{
    if (s_ov.grid) {
        drawBatches(cl, t, fmt, w, h, &s_ov.ctx, s_ov.textBatches, s_ov.topFirst, false);
    }
}

/* ------------------------------------------------------------ the capture
 * rd.h rd_capture_presented: the output of the next present, copied before
 * the overlay into a texture of the output's format and read back after the
 * submit.  The headless output and the swapchain image both allow copies
 * (RHI_TEX_COPY_SRC; Vulkan's swapchain is created with transfer-source
 * usage), so the window build needs no offscreen present of its own. */
static struct {
    int armed, copied;
    char path[1024];
    RhiTexture tex;
    RhiState state;
    uint32_t w, h;
    uint32_t maxW; /* rd_capture_presented_max's width limit, 0: none */
    RhiFormat fmt;
    int result; /* 1 written, -1 failed, 0 none since the last rd_capture_result */
    char done[1024];
    int photo; /* this present's copy serves rd_capture_presented (not only the shot) */
} s_cap;

/* rd.h rd_capture_shot: its own request beside the capture's, the copy
 * (s_cap.tex) shared when both are armed at one present */
static struct {
    int armed;          /* waiting for a present */
    int copied;         /* this present's copy holds it: cropped and handed on at the finish */
    int dropped;        /* fn(NULL) at the finish */
    uint32_t maxFrame;  /* the last frame begun when it was armed */
    uint32_t dropFrame; /* the frame of the present that came too late, 0 for a failed copy */
    RhiRect box;        /* the presentation box, inside the output */
    RdShotFn fn;
    void *user;
} s_shot;

/* rd_shot_late.h: the state picture copied into a readback buffer by the
 * present's list and read at its slot's recycle, or on OpenGL into a texture
 * another thread reads */
static struct {
    RhiBuffer buf;
    uint64_t size;
    uint32_t pitch;      /* the buffer's row, bytes */
    RhiTexture tex;      /* OpenGL's (rhi.h rhi_read_later) */
    int ask;             /* tex copied by this present's list: asked for after its submit */
    double copyMs;       /* the copy into buf, this thread's time in its present */
    int pending;         /* copied, not yet read */
    uint32_t slot;       /* the frame slot of the present that copied it */
    uint32_t w, h;       /* the box copied */
    RhiRect box;         /* in the output */
    uint32_t outW, outH; /* the output then */
    RhiFormat fmt;       /* the output's format */
    double t0;           /* its recording, rd__now_ms */
    uint32_t recycles;   /* recycles of other slots since */
} s_late;

/* the shot's lines (one a pause): the first 8, then every 100th */
static bool shotLogNow(void)
{
    static unsigned n;
    n++;
    return n <= 8 || n % 100 == 0;
}

/* the shot's fn, told once (the request forgotten first, so fn may arm
 * the next one) */
static void shotHand(uint8_t *rgba, uint32_t w, uint32_t h)
{
    const RdShotFn fn = s_shot.fn;
    void *user = s_shot.user;
    s_shot.fn = NULL;
    s_shot.user = NULL;
    if (fn) {
        fn(rgba, w, h, user);
    } else {
        free(rgba);
    }
}

/* the late picture let go, its texture too; 1 when one was pending */
static int shotLateForget(void)
{
    const int was = s_late.pending;
    s_late.pending = 0;
    s_late.ask = 0;
    if (s_late.tex.id) {
        rhi_read_later_drop();
        rhi_destroy_texture(s_late.tex);
        s_late.tex = (RhiTexture){0};
    }
    return was;
}

bool rd_capture_shot(RdShotFn fn, void *user)
{
    if (!g_rd.hasDevice || !fn) {
        return false;
    }
    (void)rd_thread_drain(); /* no present of the render thread reads the request now */
    if (s_shot.armed) {
        s_shot.armed = 0;
        shotHand(NULL, 0, 0); /* replaced before a present took it */
    }
    if (shotLateForget()) {
        shotHand(NULL, 0, 0); /* replaced before its slot came round (rd_shot_late.h) */
    }
    s_shot.fn = fn;
    s_shot.user = user;
    s_shot.maxFrame = g_rd.frameCounter;
    s_shot.armed = 1;
    return true;
}

/* rd_capture_shot_arm's answer, stored by the present's thread; ready
 * once written (the game thread takes it) */
static struct {
    uint8_t *px;
    uint32_t w, h;
    int ready;
} s_shotDone;

static void shotDeferred(uint8_t *rgba, uint32_t w, uint32_t h, void *user)
{
    (void)user;
    s_shotDone.px = rgba;
    s_shotDone.w = rgba ? w : 0;
    s_shotDone.h = rgba ? h : 0;
    __atomic_store_n(&s_shotDone.ready, 1, __ATOMIC_RELEASE);
}

static void shotDoneForget(void)
{
    if (__atomic_load_n(&s_shotDone.ready, __ATOMIC_ACQUIRE)) {
        free(s_shotDone.px);
        s_shotDone.px = NULL;
        __atomic_store_n(&s_shotDone.ready, 0, __ATOMIC_RELEASE);
    }
}

bool rd_capture_shot_arm(void)
{
    if (!g_rd.hasDevice) {
        return false;
    }
    rd_capture_shot_cancel(); /* an earlier request and an answer not taken go */
    return rd_capture_shot(shotDeferred, NULL);
}

int rd_capture_shot_take(uint8_t **rgba, uint32_t *w, uint32_t *h)
{
    if (!__atomic_load_n(&s_shotDone.ready, __ATOMIC_ACQUIRE)) {
        return 0;
    }
    *rgba = s_shotDone.px;
    *w = s_shotDone.w;
    *h = s_shotDone.h;
    s_shotDone.px = NULL;
    __atomic_store_n(&s_shotDone.ready, 0, __ATOMIC_RELEASE);
    return 1;
}

void rd_capture_shot_cancel(void)
{
    (void)rd_thread_drain();
    shotDoneForget(); /* an answer not taken goes too */
    /* a copy not yet read is not read (rd_shot_late.h) */
    if (shotLateForget() || s_shot.armed) {
        s_shot.armed = 0;
        s_shot.fn = NULL;
        s_shot.user = NULL;
    }
}

bool rd_present_box_size(uint32_t *w, uint32_t *h)
{
    uint32_t ow, oh;
    RhiRect box;
    if (!rd__last_present_box(&ow, &oh, &box) || box.w == 0 || box.h == 0) {
        return false;
    }
    *w = box.w;
    *h = box.h;
    return true;
}

bool rd_capture_presented(const char *png)
{
    if (!g_rd.hasDevice || !png || !png[0] || strlen(png) >= sizeof(s_cap.path)) {
        return false;
    }
    (void)rd_thread_drain(); /* no present of the render thread reads the request now */
    strcpy(s_cap.path, png);
    s_cap.armed = 1;
    s_cap.maxW = 0;
    s_cap.result = 0;
    return true;
}

bool rd_capture_presented_max(const char *png, uint32_t maxW)
{
    if (!rd_capture_presented(png)) {
        return false;
    }
    s_cap.maxW = maxW;
    return true;
}

/* src (w x h RGBA8) averaged down to dw x dh by area: each destination
 * pixel is the mean of the source pixels its footprint covers (whole
 * pixels, the footprint's edges rounded), in a malloc block; NULL when
 * memory is short */
static uint8_t *boxDownscale(const uint8_t *src, uint32_t w, uint32_t h, uint32_t dw, uint32_t dh)
{
    uint8_t *dst = malloc((size_t)dw * dh * 4);

    if (!dst) {
        return NULL;
    }
    for (uint32_t y = 0; y < dh; y++) {
        const uint32_t y0 = (uint32_t)((uint64_t)y * h / dh);
        uint32_t y1 = (uint32_t)((uint64_t)(y + 1) * h / dh);

        y1 = y1 > y0 ? y1 : y0 + 1;
        for (uint32_t x = 0; x < dw; x++) {
            const uint32_t x0 = (uint32_t)((uint64_t)x * w / dw);
            uint32_t x1 = (uint32_t)((uint64_t)(x + 1) * w / dw);
            uint64_t sum[4] = {0, 0, 0, 0};

            x1 = x1 > x0 ? x1 : x0 + 1;
            for (uint32_t sy = y0; sy < y1; sy++) {
                const uint8_t *p = src + ((size_t)sy * w + x0) * 4;

                for (uint32_t sx = x0; sx < x1; sx++, p += 4) {
                    sum[0] += p[0];
                    sum[1] += p[1];
                    sum[2] += p[2];
                    sum[3] += p[3];
                }
            }
            const uint64_t n = (uint64_t)(x1 - x0) * (y1 - y0);
            uint8_t *d = dst + ((size_t)y * dw + x) * 4;

            for (int c = 0; c < 4; c++) {
                d[c] = (uint8_t)((sum[c] + n / 2) / n);
            }
        }
    }
    return dst;
}

bool rd__capture_armed(void)
{
    return s_cap.armed != 0 || s_shot.armed != 0;
}

bool rd__capture_pending(void)
{
    /* the upscaler's pictures copied (rd_upscale_capture.h): their picture's
     * submit stays here, where rd__capture_finish writes them */
    return s_cap.copied != 0 || s_shot.copied != 0 || s_shot.dropped != 0 || s_late.ask != 0 ||
           rd__upscale_capture_copied();
}

int rd_capture_result(char *path, uint32_t pathSize)
{
    const int r = s_cap.result;
    if (r != 0 && path && pathSize) {
        strncpy(path, s_cap.done, pathSize - 1);
        path[pathSize - 1] = '\0';
    }
    s_cap.result = 0;
    return r;
}

/* the shot armed: this present takes it (its frame was begun by the time
 * it was armed, the box inside the output) or drops it */
static void shotTake(const RhiRect *box)
{
    if (!s_shot.armed) {
        return;
    }
    s_shot.armed = 0;
    RdPresentInfo pi;
    const uint32_t frame = rd_last_present_info(&pi) ? pi.frame : 0;
    const int64_t x0 = box->x > 0 ? box->x : 0, y0 = box->y > 0 ? box->y : 0;
    int64_t x1 = (int64_t)box->x + box->w, y1 = (int64_t)box->y + box->h;
    x1 = x1 < (int64_t)s_outW ? x1 : (int64_t)s_outW;
    y1 = y1 < (int64_t)s_outH ? y1 : (int64_t)s_outH;
    if (frame > s_shot.maxFrame || x1 <= x0 || y1 <= y0) {
        s_shot.dropped = 1;
        s_shot.dropFrame = frame > s_shot.maxFrame ? frame : 0;
        return;
    }
    s_shot.box = (RhiRect){(int32_t)x0, (int32_t)y0, (uint32_t)(x1 - x0), (uint32_t)(y1 - y0)};
    s_shot.copied = 1;
}

/* the output, out (RENDER_TARGET), into the capture texture; out goes back
 * to RENDER_TARGET for the overlay.  inPass: the output's pass is open
 * (rd__present_record); a copy cannot be recorded inside a pass, so it is
 * ended before the copy and a pass that loads the output is opened after
 * it, for the overlay to draw in.  box: the presentation box (the shot's
 * crop) */
/* the state picture alone, none pending: the box into the readback buffer or
 * OpenGL's texture in this list, read later (rd_shot_late.h); false: the
 * read with a wait */
static bool shotLateOn(void)
{
    const char *env = getenv("ICO_RD_SHOT_LATE"); /* 0: the tests' reference */
    return env == NULL || env[0] != '0';
}

static bool shotLateRecord(RhiCommandList cl, RhiTexture out, RhiState *outState, bool inPass)
{
    if (s_cap.armed || !s_shot.copied || s_late.pending || !shotLateOn() ||
        (s_outFormat != RHI_FMT_RGBA8_UNORM && s_outFormat != RHI_FMT_BGRA8_UNORM)) {
        return false;
    }
    const RhiRect b = s_shot.box;
    const uint32_t align =
        rhi_limits()->copyRowPitchAlign > 1u ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t pitch = (b.w * 4u + align - 1u) / align * align;
    const uint64_t need = (uint64_t)pitch * b.h;
    const bool later = rhi_read_later_ok();
    if (need == 0) {
        return false;
    }
    if (later) {
        s_late.tex = rhi_create_texture(&(RhiTextureDesc){
            b.w, b.h, 1, s_outFormat, RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST, "rd state picture", 0});
        if (!s_late.tex.id) {
            return false;
        }
    }
    if (s_late.buf.id && s_late.size < need) {
        rhi_destroy_buffer(s_late.buf);
        s_late.buf = (RhiBuffer){0};
    }
    if (!later && !s_late.buf.id) {
        s_late.buf = rhi_create_buffer(&(RhiBufferDesc){need, RHI_BUF_COPY_DST | RHI_BUF_READBACK,
                                                        RHI_MEM_READBACK, "rd state picture"});
        s_late.size = s_late.buf.id ? need : 0;
        if (!s_late.buf.id) {
            return false;
        }
    }
    if (inPass) {
        rhi_cmd_end_render_pass(cl);
    }
    rd__transition(cl, out, outState, RHI_STATE_COPY_SRC);
    if (later) {
        RhiState ts = RHI_STATE_UNDEFINED;
        rd__transition(cl, s_late.tex, &ts, RHI_STATE_COPY_DST);
        rhi_cmd_copy_texture(cl, out, b, s_late.tex, 0, 0);
    } else {
        /* recorded on the other graphics APIs; OpenGL makes it here, and it
           may wait there as a read does (rd_shot_late.h) */
        const double c0 = rd__now_ms();
        rhi_cmd_copy_texture_to_buffer(cl, out, RHI_ASPECT_COLOR, b, s_late.buf, 0, pitch);
        if (rhi_backend_is_gl(rhi_backend())) {
            rd__fake_read_hold();
        }
        s_late.copyMs = rd__now_ms() - c0;
        rd__long_read(s_late.copyMs, RD_READ_SITE_OF("the state picture's copy into a buffer"), b.w,
                      b.h);
    }
    rd__transition(cl, out, outState, RHI_STATE_RENDER_TARGET);
    if (inPass) {
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = out;
        p.color[0].load = RHI_LOAD_LOAD;
        p.colorCount = 1;
        p.width = s_outW;
        p.height = s_outH;
        rhi_cmd_begin_render_pass(cl, &p);
    }
    s_shot.copied = 0;
    s_late.pending = 1;
    s_late.ask = later;
    s_late.pitch = pitch;
    s_late.slot = rhi_frame_slot();
    s_late.w = b.w;
    s_late.h = b.h;
    s_late.box = b;
    s_late.outW = s_outW;
    s_late.outH = s_outH;
    s_late.fmt = s_outFormat;
    s_late.t0 = rd__now_ms();
    s_late.recycles = 0;
    return true;
}

/* the picture's bytes to its fn, opaque; what: how it was read */
static void shotLateHand(uint8_t *crop, const char *what)
{
    if (!crop) {
        rd__log("state picture: not taken: %s", what);
    } else {
        for (size_t i = 3; i < (size_t)s_late.w * s_late.h * 4u; i += 4) {
            crop[i] = 255; /* as the read with a wait */
        }
        if (shotLogNow()) {
            rd__log("state picture: %ux%u from the %ux%u output (the box at %d,%d), %s", s_late.w,
                    s_late.h, s_late.outW, s_late.outH, s_late.box.x, s_late.box.y, what);
        }
    }
    shotHand(crop, crop ? s_late.w : 0, crop ? s_late.h : 0);
}

/* OpenGL's: asked for after the present's submit, then looked for at every
 * present and recycle; never waited for */
static void shotLaterPoll(void)
{
    uint8_t *px = NULL;
    double ms = 0.0;
    char what[160];
    if (s_late.ask) {
        s_late.ask = 0;
        if (!rhi_read_later(s_late.tex, s_late.w, s_late.h)) {
            (void)shotLateForget();
            shotLateHand(NULL, "its read could not be handed to the other thread");
        }
        return;
    }
    const int r = rhi_read_later_take(&px, &ms);
    if (r == 0) {
        return;
    }
    (void)shotLateForget();
    snprintf(what, sizeof(what),
             r > 0 ? "read by another thread in %.1f ms, this one drawing meanwhile (%.1f ms after "
                     "its present)"
                   : "its read on another thread failed",
             ms, rd__now_ms() - s_late.t0);
    shotLateHand(px, what);
}

void rd__shot_late_collect(uint32_t slot)
{
    if (!s_late.pending) {
        return;
    }
    if (s_late.tex.id) {
        shotLaterPoll();
        return;
    }
    if (slot != s_late.slot) {
        s_late.recycles++;
        return;
    }
    s_late.pending = 0;
    const size_t row = (size_t)s_late.w * 4u;
    const double c0 = rd__now_ms(); /* the copy out of the readback, on this thread */
    const uint8_t *src = s_late.buf.id ? rhi_map_buffer(s_late.buf) : NULL;
    uint8_t *crop = src ? malloc(row * s_late.h) : NULL;
    char what[240];
    snprintf(what, sizeof(what), "its readback could not be read");
    if (crop) {
        for (uint32_t y = 0; y < s_late.h; y++) {
            memcpy(crop + y * row, src + (size_t)y * s_late.pitch, row);
        }
        if (s_late.fmt == RHI_FMT_BGRA8_UNORM) {
            for (size_t i = 0; i < row * s_late.h; i += 4) {
                const uint8_t t = crop[i];
                crop[i] = crop[i + 2];
                crop[i + 2] = t;
            }
        }
        /* the buffer serves one picture a pause: let go now (its destroy
           waits for the frames in flight, rhi.h), made again at the next
           pause, so its size is not held through play (issue 123) */
        const uint64_t kb = s_late.size / 1024u;
        rhi_destroy_buffer(s_late.buf);
        s_late.buf = (RhiBuffer){0};
        s_late.size = 0;
        snprintf(what, sizeof(what),
                 "read at its slot's recycle %u pictures later (%.1f ms after its present); on "
                 "the replaying thread the copy into the buffer %.1f ms and out of it %.1f ms, "
                 "its %llu KB buffer let go",
                 s_late.recycles + 1u, rd__now_ms() - s_late.t0, s_late.copyMs, rd__now_ms() - c0,
                 (unsigned long long)kb);
    }
    shotLateHand(crop, what);
}

static void captureRecord(RhiCommandList cl, RhiTexture out, RhiState *outState, bool inPass,
                          const RhiRect *box)
{
    shotTake(box);
    if (shotLateRecord(cl, out, outState, inPass)) {
        return; /* read at the slot's recycle, no wait (rd_shot_late.h) */
    }
    if (!s_cap.armed && !s_shot.copied) {
        return;
    }
    s_cap.photo = s_cap.armed;
    s_cap.armed = 0;
    if (!s_cap.tex.id || s_cap.w != s_outW || s_cap.h != s_outH || s_cap.fmt != s_outFormat) {
        if (s_cap.tex.id) {
            rhi_destroy_texture(s_cap.tex);
        }
        s_cap.tex = rhi_create_texture(&(RhiTextureDesc){s_outW, s_outH, 1, s_outFormat,
                                                         RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST,
                                                         "rd photo capture", 0});
        s_cap.state = RHI_STATE_UNDEFINED;
        s_cap.w = s_outW;
        s_cap.h = s_outH;
        s_cap.fmt = s_outFormat;
    }
    if (!s_cap.tex.id) {
        if (s_cap.photo) {
            rd__log("photo: capture %s: no texture for %ux%u", s_cap.path, s_outW, s_outH);
            snprintf(s_cap.done, sizeof(s_cap.done), "%s", s_cap.path);
            s_cap.result = -1;
        }
        if (s_shot.copied) {
            s_shot.copied = 0;
            s_shot.dropped = 1;
            s_shot.dropFrame = 0;
        }
        return;
    }
    if (inPass) {
        rhi_cmd_end_render_pass(cl);
    }
    rd__transition(cl, out, outState, RHI_STATE_COPY_SRC);
    rd__transition(cl, s_cap.tex, &s_cap.state, RHI_STATE_COPY_DST);
    rhi_cmd_copy_texture(cl, out, (RhiRect){0, 0, s_outW, s_outH}, s_cap.tex, 0, 0);
    rd__transition(cl, out, outState, RHI_STATE_RENDER_TARGET);
    if (inPass) {
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = out;
        p.color[0].load = RHI_LOAD_LOAD;
        p.colorCount = 1;
        p.width = s_outW;
        p.height = s_outH;
        rhi_cmd_begin_render_pass(cl, &p);
    }
    s_cap.copied = 1;
}

void rd__capture_finish(void)
{
    /* the upscaler's pictures F12 asked for (rd_upscale_capture.h): written
     * before this present's picture, so the bug-report zip finds them */
    (void)rd__upscale_capture_finish();
    if (s_shot.dropped) {
        s_shot.dropped = 0;
        if (shotLogNow()) {
            if (s_shot.dropFrame != 0) {
                rd__log("state picture: not taken: the first present after the request showed "
                        "frame %u, later than frame %u it asked for",
                        s_shot.dropFrame, s_shot.maxFrame);
            } else {
                rd__log("state picture: not taken: no copy of the %ux%u output", s_outW, s_outH);
            }
        }
        shotHand(NULL, 0, 0);
    }
    if (s_late.pending && s_late.tex.id) {
        shotLaterPoll();
    }
    if (!s_cap.copied) {
        return;
    }
    s_cap.copied = 0;
    const double t0 = rd__now_ms();
    const size_t n = (size_t)s_cap.w * s_cap.h * 4;
    uint8_t *px = malloc(n);
    bool ok = px && rd__read_rhi_texture(s_cap.tex, &s_cap.state, s_cap.w, s_cap.h, px, n);
    if (ok && s_cap.fmt == RHI_FMT_BGRA8_UNORM) {
        for (size_t i = 0; i < n; i += 4) {
            const uint8_t b = px[i];
            px[i] = px[i + 2];
            px[i + 2] = b;
        }
    }
    if (s_shot.copied) {
        /* the box's rows, opaque */
        s_shot.copied = 0;
        const RhiRect b = s_shot.box;
        const bool fits = (uint64_t)b.x + b.w <= s_cap.w && (uint64_t)b.y + b.h <= s_cap.h;
        uint8_t *crop = ok && fits ? malloc((size_t)b.w * b.h * 4) : NULL;
        if (crop) {
            for (uint32_t y = 0; y < b.h; y++) {
                memcpy(crop + (size_t)y * b.w * 4, px + ((size_t)(b.y + y) * s_cap.w + b.x) * 4,
                       (size_t)b.w * 4);
            }
            for (size_t i = 3; i < (size_t)b.w * b.h * 4; i += 4) {
                crop[i] = 255;
            }
            if (shotLogNow()) {
                rd__log("state picture: %ux%u from the %ux%u output (the box at %d,%d), read "
                        "back in %.1f ms",
                        b.w, b.h, s_cap.w, s_cap.h, b.x, b.y, rd__now_ms() - t0);
            }
        } else {
            rd__log("state picture: not taken: the %ux%u output could not be read back", s_cap.w,
                    s_cap.h);
        }
        shotHand(crop, crop ? b.w : 0, crop ? b.h : 0);
    }
    if (!s_cap.photo) {
        free(px);
        return;
    }
    s_cap.photo = 0;
    uint32_t ow = s_cap.w, oh = s_cap.h;
    if (ok && s_cap.maxW != 0 && s_cap.w > s_cap.maxW) {
        /* wider than the limit: the same picture at maxW wide */
        const uint32_t dw = s_cap.maxW;
        const uint32_t dh = (uint32_t)(((uint64_t)s_cap.h * dw + s_cap.w / 2) / s_cap.w);
        uint8_t *small = boxDownscale(px, s_cap.w, s_cap.h, dw, dh > 0 ? dh : 1);

        if (small) {
            free(px);
            px = small;
            ow = dw;
            oh = dh > 0 ? dh : 1;
        }
    }
    ok = ok && rd_write_png(s_cap.path, px, ow, oh, ow * 4, 0);
    free(px);
    if (ow != s_cap.w || oh != s_cap.h) {
        rd__log("photo: capture %ux%u written at %ux%u (the bug-report picture's width limit %u) "
                "%s %s",
                s_cap.w, s_cap.h, ow, oh, s_cap.maxW, ok ? "to" : "failed:", s_cap.path);
    } else {
        rd__log("photo: capture %ux%u %s %s", s_cap.w, s_cap.h,
                ok ? "written to" : "failed:", s_cap.path);
    }
    snprintf(s_cap.done, sizeof(s_cap.done), "%s", s_cap.path);
    s_cap.result = ok ? 1 : -1;
}

/* rd_present_blank's pass: the output cleared to 0, the
 * overlay on it */
static void blankRecord(RhiCommandList cl, RhiTexture out, RhiState *outState)
{
    rd__transition(cl, out, outState, RHI_STATE_RENDER_TARGET);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = out;
    p.color[0].load = RHI_LOAD_CLEAR;
    p.colorCount = 1;
    p.width = s_outW;
    p.height = s_outH;
    rhi_cmd_begin_render_pass(cl, &p);
    rhi_cmd_end_render_pass(cl);
    RhiRect box;
    outputBox(s_outW, s_outH, &box);
    overlayRecord(cl, out, &box, false, false);
    outFinish(cl);
}

/* The present's own reasons to read DISPLAY itself, beside the box blit's
 * one sample (rd_present_scene.h; 0 none): the steps of rd__present_record
 * below that read DISPLAY first or instead */
int rd__present_scene_present_why(void)
{
    if (rd__crt_on()) {
        return RD_PS_WHY_CRT;
    }
    if (g_rd.downsample) {
        return RD_PS_WHY_DOWNSAMPLE;
    }
    if (s_present.lineDouble && !g_rd.fullHeight) {
        return RD_PS_WHY_LINES;
    }
    if (depthWanted()) {
        return RD_PS_WHY_DEPTH;
    }
    if (g_rd.settings.upscale != RD_UPSCALE_OFF) {
        return RD_PS_WHY_UPSCALER; /* FSR 1.0 reads DISPLAY (rd_fsr1.c) */
    }
    if (rd__capture_armed() || rd__capture_pending()) {
        return RD_PS_WHY_CAPTURE;
    }
    const RdTargetRec *disp = rd__target_rec(RD_TARGET_DISPLAY + 1);
    if (disp && s_outW && s_outH) {
        RhiRect box;
        outputBox(s_outW, s_outH, &box);
        if (reduceApplies(disp->tw, disp->th, &box, sourceCrop(disp, disp->tw))) {
            return RD_PS_WHY_REDUCE;
        }
    }
    return 0;
}

#if ICO_DIAG179
static void d179MarkerRecord(RhiCommandList cl, RdTargetRec *disp);
#endif

/* the reduction into the window's present facts (rd_reduce_window.h): the
 * box blit of DISPLAY as rd__present_record draws it below where nothing
 * else reads DISPLAY (pw, the present's own reasons: 0 none) */
static int rwinWhy(const RdTargetRec *disp, int pw)
{
    RdRwinPresent p;
    memset(&p, 0, sizeof(p));
    p.presentWhy = pw;
    if (!pw && s_outW && s_outH) {
        RhiRect box;
        outputBox(s_outW, s_outH, &box);
        const float crop = sourceCrop(disp, disp->tw);
        float u0, u1;
        const bool snapped = snapWindow(disp->tw, crop, box.w, &u0, &u1);
        p.oneTexel = (crop == 0.0f && disp->tw == box.w && disp->th == box.h) ||
                     (snapped && disp->th == box.h);
        p.whole = u0 == floorf(u0) && disp->th == box.h;
        p.tone = rd__tone_active();
        p.pipe = rd__present_scene_ready(s_outFormat);
    }
    return rd__rwin_present_why(&p);
}

/* rd__present_one_linear (rd_present_scene.h): the box blit's filter left
 * as the settings give it at one texel a pixel (the tests' A/B against the
 * nearest read; the replay tool's --present-linear), and how many presents
 * it applied to */
static struct {
    bool on;
    uint32_t n;
} s_oneLinear;

uint32_t rd__present_one_linear(int on)
{
    if (on >= 0) {
        s_oneLinear.on = on != 0;
    }
    return s_oneLinear.n;
}

void rd__present_record(RhiCommandList cl)
{
    if (s_turnFailed) {
        rd__prerotate_blank(cl, s_backbuffer, &s_backbufferState, s_outW, s_outH, s_turns);
        return;
    }
    if (s_blank) {
        blankRecord(cl, outTex(), outStateOf());
        return;
    }
    RdTargetRec *disp = rd__target_rec(RD_TARGET_DISPLAY + 1);
    if (!disp || !disp->color.id) {
        return;
    }
    const RdPresentPreset *pr = &s_present;
    RhiTexture out = outTex();
    RhiState *outState = outStateOf();
    /* the present from SCENE (rd_present_scene.c): an owed DISPLAY sampled
     * from SCENE by the box blit where nothing else here reads DISPLAY,
     * else drawn from SCENE first, in this list before its first pass */
    bool fromScene = false;
    if (rd__present_scene_owed()) {
        int why = rd__present_scene_present_why();
        fromScene = why == 0 && rd__present_scene_ready(s_outFormat);
        if (rd__present_scene_exact()) {
            /* the reduction into the window (rd_reduce_window.h): the box
             * blit one texel a pixel at whole texels and rows, no colour
             * adjustment; else DISPLAY drawn from SCENE first, as below */
            const int rw = rwinWhy(disp, why);
            rd__rwin_present_note(rw, s_outW, s_outH, s_turns);
            fromScene = rw == RD_RWIN_P_TAKEN;
            why = fromScene ? 0 : (why ? why : RD_PS_WHY_WINFORM);
        }
        if (!fromScene) {
            (void)rd__present_scene_draw(cl, why ? why : RD_PS_WHY_DEVICE);
        }
    } else {
        /* a debt whose SCENE or DISPLAY was made again outside a replay:
         * the draw drops it, and for a remade SCENE says DISPLAY holds an
         * older picture and turns the path off (rd_present_scene.c
         * rd__present_scene_draw), instead of presenting it unsaid */
        (void)rd__present_scene_draw(cl, RD_PS_WHY_READBACK);
    }

#if ICO_DIAG179
    d179MarkerRecord(cl, disp); /* the test build's first-screen marker, while asked */
#endif
    RhiTexture src = disp->color;
    uint32_t sw = disp->tw, sh = disp->th;
    rd__transition(cl, disp->color, &disp->colorState, RHI_STATE_SHADER_READ);
    RhiRect box;
    outputBox(s_outW, s_outH, &box);
    rd__note_present_box(s_outW, s_outH, &box); /* for the tests */
    memset(s_redDown, 0, sizeof(s_redDown));
    memset(s_redWin, 0, sizeof(s_redWin));
    s_redNoted = true;
    rd__fsr1_present_begin();
    /* Downsampling: DISPLAY at its GS size first, then everything below as
     * at 1x (step 1 reads src, sw, sh) */
    const bool downsampled = downsampleRecord(cl, disp, &src, &sw, &sh);
    /* the CRT filter draws the box from DISPLAY's own lines (its
     * scanlines are the PS2's field lines), in place of steps 1 and 2; off,
     * or when it cannot draw, nothing below changes */
    const int mirror = pr->mirror && rd__mirror_on();
    bool filtered = false, uiInPicture = false;
    RhiRect crtBox = box; /* the picture's box under the filter (the shot's crop) */
    if (rd__crt_on()) {
        /* the filter's box: its grid's shape (the exact width in whole
         * columns, rd__crt_grid), box at 4:3 */
        RhiRect cbox;
        rd__crt_box(s_outW, s_outH, &cbox);
        crtBox = cbox;
        if (depthWanted()) {
            /* the filter replaces the box blit that carries the effects depth */
            rd__log_once(RD_ONCE_EFFECTS_DEPTH_CRT,
                         "effects depth is not available with the CRT filter");
        }
        rd__transition(cl, out, outState, RHI_STATE_RENDER_TARGET);
        rd__perf_post(cl, RD_PERF_POST_CRT); /* the GPU timing's CRT stretch */
        const bool ui = rd__overlay_grid_pending();
        bool capOk = true;
        if (ui && rd__capture_armed()) {
            /* a capture never carries the port's UI; under
             * the CRT filter that UI is inside the filtered picture, so the
             * capture takes a pass without it and the shown picture a
             * second pass with it */
            capOk =
                rd__crt_record(cl, disp, out, s_outFormat, s_outW, s_outH, &cbox, mirror, false);
            if (capOk) {
                captureRecord(cl, out, outState, false, &cbox);
            }
        }
        /* a failed capture pass: the box blit below, the capture before the
         * overlay as without the filter */
        filtered = capOk &&
                   rd__crt_record(cl, disp, out, s_outFormat, s_outW, s_outH, &cbox, mirror, true);
        uiInPicture = filtered && ui;
        rd__perf_post(cl, -1);
    }
    /* the full-height scene: DISPLAY already has every line */
    if (!filtered && pr->lineDouble && !g_rd.fullHeight) {
        const uint32_t lw = sw, lh = sh * 2;
        if (!g_rd.presentLines.id || g_rd.presentLinesW != lw || g_rd.presentLinesH != lh) {
            if (g_rd.presentLines.id) {
                rhi_destroy_texture(g_rd.presentLines);
            }
            g_rd.presentLines = rhi_create_texture(
                &(RhiTextureDesc){lw, lh, 1, RHI_FMT_RGBA8_UNORM,
                                  RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED, "rd present lines", 0});
            g_rd.presentLinesState = RHI_STATE_UNDEFINED;
            g_rd.presentLinesW = lw;
            g_rd.presentLinesH = lh;
        }
        rd__transition(cl, g_rd.presentLines, &g_rd.presentLinesState, RHI_STATE_RENDER_TARGET);
        const RhiRect full = {0, 0, lw, lh};
        blit(cl, src, sw, sh, g_rd.presentLines, RHI_FMT_RGBA8_UNORM, lw, lh, RHI_LOAD_DONT_CARE,
             &full, NULL, pr->doubleFilter, 0, 0.0f, false, false);
        rd__transition(cl, g_rd.presentLines, &g_rd.presentLinesState, RHI_STATE_SHADER_READ);
        src = g_rd.presentLines;
        sw = lw;
        sh = lh;
    }
    /* the output's pass, open from the box blit to the end of the overlay
     * without the CRT filter and the effects depth: the deferred text and
     * both overlay layers draw in the blit's pass instead of a pass each.
     * The draws, their order, blend states, viewports and scissors are
     * those of the separate passes, and those passes only loaded what the
     * one before stored on the same single colour attachment, so the
     * pixels are the same, and a tile-based GPU does not write the output
     * out and read it back between them.  The CRT filter and the effects
     * depth keep a pass each */
    bool open = false;
    s_folded = false;
    s_ovTurns = 0;
    /* the turn in the box blit (rd_turn_fold.h): the ledger's row as this
     * present's swapchain has it (on: the fold may run; each present still
     * checks what it draws) */
    const bool foldOn = rd__turn_fold_on(s_turns != 0 && !s_turnFailed);
    /* and the present drawn turned whole, scaled and with the overlay
     * (rd_turn_all.h), where the fold refuses it */
    const bool allAsked = s_turns != 0 && !s_turnFailed && rd__turn_all_asked();
    if (!filtered) {
        /* with the effects depth when asked for and an
         * effects program is loaded (never under the CRT filter, even when
         * it could not draw) */
        /* the frame's columns past its exact width left out (none at 4:3) */
        float crop = sourceCrop(disp, sw);
        RdFilter scaleFilter = pr->scaleFilter;
        float su0, su1; /* the one-texel-a-pixel window (snapWindow): no FSR 1.0 there */
        const bool snapped = snapWindow(sw, crop, box.w, &su0, &su1);
        /* anti-aliasing (or a scaled scene with more texels than the box
         * has pixels): the source box-averaged to the box first
         * (reduceRecord; the reduce takes the crop; the box blit is then
         * one texel a pixel, nearest).  Not after the downsample: its
         * picture is presented as 1x is */
        bool reduced = false;
        if (!downsampled && reduceRecord(cl, &src, &sw, &sh, &box, crop)) {
            crop = 0.0f;
            scaleFilter = RD_FILTER_NEAREST;
            reduced = true;
        } else if (rd__fsr1_record(cl, &src, &sw, &sh, &box, crop, snapped)) {
            /* Upscaling: FSR 1.0 (rd_fsr1.c): fewer texels than the box has
             * pixels on both axes, EASU and RCAS into a texture of the box's
             * size (the crop taken in EASU), which the box blit draws one
             * texel a pixel, nearest; the mirror stays the box blit's (a
             * nearest flip, as after the reduce, so the effects depth flips
             * with the colour) */
            crop = 0.0f;
            scaleFilter = RD_FILTER_NEAREST;
            reduced = true;
        }
        /* Full pixel off: the game's border over the picture (the scissor
         * inset, the viewport the box's) */
        RhiRect mask;
        const RhiRect *sc =
            rd__border_mask(&box, rd__frame_wexact(), g_rd.gsH, &mask) ? &mask : NULL;
        /* the colour adjustment in this blit (Options > Picture's tone
         * rows; rd_tone.h): the finished picture's colour, the box alone
         * (the bars stay the cleared black) */
        const bool tone = rd__tone_active();
        /* one texel a pixel: each pixel centre on a texel's centre, read
         * nearest.  A linear filter there returns the texel only if the
         * device rounds the coordinate's error (a float error, about 1e-4
         * texel) to a weight of 0; Vulkan leaves that rounding to the device
         * (subTexelPrecisionBits), and a weight of 1/256 moves a level where
         * the neighbour differs by 128 or more.  Nearest takes the texel
         * whatever the error below half a texel (the fold's Load the same) */
        const bool oneTexel =
            (crop == 0.0f && sw == box.w && sh == box.h) || (!reduced && snapped && sh == box.h);
        if (oneTexel && s_oneLinear.on && scaleFilter != RD_FILTER_NEAREST) {
            s_oneLinear.n++; /* the test's A/B: the filter as it was before (linear) */
        } else if (oneTexel) {
            scaleFilter = RD_FILTER_NEAREST;
        }
        if ((foldOn || allAsked) && s_turns && !s_turnFailed) {
            /* the box blit alone, one texel a pixel (snapped, or after the
             * reduce or FSR 1.0): drawn turned into the image itself; any
             * other draw of this present keeps the turn pass */
            const RdTurnFoldPresent fp = {
                .crt = rd__crt_on(),
                .depth = depthWanted(),
                .scene = fromScene && src.id == disp->color.id && !rd__present_scene_exact(),
                .oneToOne = oneTexel,
                .batches = s_ov.buf.bCount,
                .capture = s_cap.armed || s_shot.armed || s_shot.copied || rd__icon_hold_asked(),
                .formatOk = s_outFormat == rd__turn_fold_format(),
            };
            int why = foldOn ? rd__turn_fold_why(&fp) : RD_TF_COUNT;
            int whyAll = RD_TA_OFF;
            if (why != RD_TF_FOLD && allAsked && rd__turn_all_on()) {
                RdTurnFoldPresent fa = fp;
                fa.formatOk = s_outFormat == rd__turn_all_format();
                whyAll = rd__turn_all_why(
                    &fa, s_ov.grid != 0,
                    rd__turn_all_range_ok(s_ov.buf.v, s_ov.buf.vCount, s_turns, s_outW, s_outH));
            }
            RhiTexture ft = {0};
            RhiState *fst = NULL;
            if (why == RD_TF_FOLD || whyAll == RD_TA_FOLD) {
                if (s_window) {
                    ft = s_backbuffer;
                    fst = &s_backbufferState;
                } else if (!rd__prerotate_twin_target(s_outW, s_outH, s_turns, &ft, &fst)) {
                    ft.id = 0;
                }
                if (why == RD_TF_FOLD) {
                    why = ft.id ? RD_TF_FOLD : RD_TF_FORMAT;
                } else {
                    whyAll = ft.id ? RD_TA_FOLD : RD_TA_FORMAT;
                }
            }
            if (foldOn) {
                rd__turn_fold_note(why, s_outW, s_outH, s_turns);
            }
            if (allAsked && why != RD_TF_FOLD) {
                rd__turn_all_note(whyAll, !fp.oneToOne, fp.batches, s_outW, s_outH);
            }
            if (why == RD_TF_FOLD || whyAll == RD_TA_FOLD) {
                s_folded = true;
                s_ovTurns = why == RD_TF_FOLD ? 0u : s_turns;
                out = ft;
                outState = fst;
            }
        }
        rd__transition(cl, out, outState, RHI_STATE_RENDER_TARGET);
        const bool depth = !s_folded && depthWanted() && !rd__crt_on() &&
                           depthBlit(cl, src, sw, sh, out, s_outFormat, s_outW, s_outH, &box, sc,
                                     scaleFilter, mirror, crop, tone);
        if (!depth) {
            open = !rd__crt_on();
            /* from SCENE: src is still DISPLAY's texture (no reduce, FSR
             * 1.0 or downsample took it: rd__present_scene_present_why) */
            s_blitScene = fromScene && src.id == disp->color.id;
            if (s_blitScene && rd__present_scene_exact() && !oneTexel) {
                /* the facts changed under the record: DISPLAY drawn after all */
                (void)rd__present_scene_draw(cl, RD_PS_WHY_WINFORM);
                rd__transition(cl, disp->color, &disp->colorState, RHI_STATE_SHADER_READ);
                s_blitScene = false;
            }
            const RhiTexture from = s_blitScene ? rd__present_scene_texture(cl) : src;
            /* folded: the image's turned size, the box and scissor turned
             * in blit (s_blitTurns) */
            const uint32_t q = s_folded ? s_turns : 0u;
            s_blitTurns = q;
            s_blitPicW = s_outW;
            s_blitPicH = s_outH;
            blit(cl, from, sw, sh, out, s_outFormat, (q & 1u) ? s_outH : s_outW,
                 (q & 1u) ? s_outW : s_outH, RHI_LOAD_CLEAR, &box, sc, scaleFilter, mirror, crop,
                 open, tone);
            s_blitTurns = 0;
            if (s_blitScene) {
                rd__present_scene_shown();
            }
            s_blitScene = false;
        }
    }
    /* the deferred text, drawn in list order with the regions and colours
     * the passes after it gave it.  None under the CRT filter (the rows are
     * in the scene, filtered with it) */
    textRecord(cl, out, open);
    /* ==== INSERTION POINT for later presentation passes ====================
     * After the box (the blit) and the deferred text, before the overlay
     * (the port's UI stays sharp above it).  Each one is a pass on `out`
     * (RHI_STATE_RENDER_TARGET at this point; a pass that samples the
     * picture copies it first or blits from `src`, `box`) with
     * rd__frame_group(s_outW, s_outH, ...) for its FrameCB, as blit() does.
     * With `open` the output's pass is still open: a new pass ends it
     * first and reopens it with RHI_LOAD_LOAD after, as captureRecord does
     * around its copy.
     * Keep the overlay last.  Under the CRT filter the filter is the last
     * pass but for the top layer (the touch controls, over the tube): the
     * main overlay is already inside it, and a pass here would draw over the
     * tube.
     * ======================================================================= */
    /* a capture takes the picture as shown, without the
     * port's own UI on the overlay (the popups, the photo HUD); under the
     * CRT filter with UI in the grid it was taken above, from a pass
     * without that UI (a no-op here then) */
    captureRecord(cl, out, outState, open, filtered ? &crtBox : &box);
    /* the title's icon capture: a picture of its pass, copied above for the
     * capture, is covered by the last picture shown before it (rd.h
     * rd_icon_hold; nothing without a hold) */
    rd__icon_hold_record(cl, out, outState, s_outFormat, s_outW, s_outH, open);
    overlayRecord(cl, out, &box, uiInPicture, open);
    s_ovTurns = 0;
    if (open) {
        rhi_cmd_end_render_pass(cl);
    }
    outFinish(cl);
}

void rd__present_finish(void)
{
    if (s_window && s_backbuffer.id) {
        const uint64_t before = rhi_present_last_id();
        rhi_present();
        rd__present_id_note(rd__present_no(), before);
    }
}

bool rd__present_will_show(void)
{
    return s_window && s_backbuffer.id;
}

void rd__present_shutdown(void)
{
    rd__prerotate_shutdown();
    s_pic = (RhiTexture){0};
    s_picState = NULL;
    s_turns = 0;
    if (g_rd.presentLines.id) {
        rhi_destroy_texture(g_rd.presentLines);
    }
    if (g_rd.presentOut.id) {
        rhi_destroy_texture(g_rd.presentOut);
    }
    g_rd.presentLines = g_rd.presentOut = (RhiTexture){0};
    if (s_cap.tex.id) {
        rhi_destroy_texture(s_cap.tex); /* the capture's texture */
    }
    memset(&s_cap, 0, sizeof(s_cap));
    (void)shotLateForget();
    if (s_late.buf.id) {
        rhi_destroy_buffer(s_late.buf); /* the state picture's readback (rd_shot_late.h) */
    }
    memset(&s_late, 0, sizeof(s_late)); /* a pending one is answered below, with nothing */
    if (s_shot.armed || s_shot.fn) {
        shotHand(NULL, 0, 0); /* a shot no present took: dropped */
    }
    memset(&s_shot, 0, sizeof(s_shot));
    rd__icon_hold_shutdown(); /* the held picture's texture */
    if (s_probe.tex.id) {
        rhi_destroy_texture(s_probe.tex); /* rd_display_probe's */
    }
    memset(&s_probe, 0, sizeof(s_probe));
    depthShutdown(); /* the effects depth */
    if (s_reduce.tex.id) {
        rhi_destroy_texture(s_reduce.tex); /* the supersampling's reduce */
    }
    memset(&s_reduce, 0, sizeof(s_reduce));
    if (s_down.tex.id) {
        rhi_destroy_texture(s_down.tex); /* the downsample's */
    }
    memset(&s_down, 0, sizeof(s_down));
    /* the last present's reduces stay noted, as its box does, for the
     * tests that read them after rd_shutdown */
    rd__crt_shutdown();  /* the CRT filter */
    rd__fsr1_shutdown(); /* FSR 1.0's two textures */
    rd__upscale_free();  /* UPSCALED (rd_upscale.c) */
    rd__fsr3_shutdown(); /* FSR 3.1's contexts (rd_fsr3.c), the GPU idle */
    /* the overlay's prims (the registration stays), the deferred text's list */
    free(s_ov.buf.v);
    free(s_ov.buf.b);
    free(s_pre.buf.v);
    free(s_pre.buf.b);
    memset(&s_pre, 0, sizeof(s_pre));
    free(s_text.p);
    s_text.p = NULL;
    s_text.n = s_text.cap = 0;
    s_ov.buf.v = NULL;
    s_ov.buf.b = NULL;
    s_ov.buf.vCap = s_ov.buf.bCap = 0;
    overlayForget();
}

bool rd_display_probe(uint8_t rgba[RD_DISPLAY_PROBE_POINTS][4])
{
    RdTargetRec *disp = rd__target_rec(rd_target(RD_TARGET_DISPLAY).id);
    if (!g_rd.hasDevice || !rgba || !disp || !disp->color.id || disp->tw < 4 || disp->th < 4 ||
        disp->format == RHI_FMT_R8_UNORM) {
        return false;
    }
    if (s_probe.tex.id && s_probe.format != disp->format) {
        rhi_wait_idle();
        rhi_destroy_texture(s_probe.tex);
        s_probe.tex = (RhiTexture){0};
    }
    if (!s_probe.tex.id) {
        s_probe.tex = rhi_create_texture(
            &(RhiTextureDesc){RD_DISPLAY_PROBE_POINTS, 1, 1, disp->format,
                              RHI_TEX_COPY_DST | RHI_TEX_COPY_SRC, "rd display probe", 0});
        s_probe.state = RHI_STATE_UNDEFINED;
        s_probe.format = disp->format;
        if (!s_probe.tex.id) {
            return false;
        }
    }
    rd__present_scene_readback(rd_target(RD_TARGET_DISPLAY).id); /* an owed DISPLAY drawn */
    const uint32_t w = disp->tw, h = disp->th;
    const uint32_t xs[RD_DISPLAY_PROBE_POINTS] = {w / 2, w / 4, 3 * w / 4, w / 4, 3 * w / 4};
    const uint32_t ys[RD_DISPLAY_PROBE_POINTS] = {h / 2, h / 4, h / 4, 3 * h / 4, 3 * h / 4};
    RhiCommandList cl = rhi_begin_commands();
    if (!cl.id) {
        return false;
    }
    rd__transition(cl, disp->color, &disp->colorState, RHI_STATE_COPY_SRC);
    rd__transition(cl, s_probe.tex, &s_probe.state, RHI_STATE_COPY_DST);
    for (int k = 0; k < RD_DISPLAY_PROBE_POINTS; k++) {
        const RhiRect r = {(int32_t)xs[k], (int32_t)ys[k], 1, 1};
        rhi_cmd_copy_texture(cl, disp->color, r, s_probe.tex, k, 0);
    }
    rhi_end_commands(cl);
    rhi_submit(cl);
    uint8_t px[RD_DISPLAY_PROBE_POINTS * 4];
    if (!rd__read_rhi_texture(s_probe.tex, &s_probe.state, RD_DISPLAY_PROBE_POINTS, 1, px,
                              sizeof(px))) {
        return false;
    }
    const bool bgra = disp->format == RHI_FMT_BGRA8_UNORM;
    for (int k = 0; k < RD_DISPLAY_PROBE_POINTS; k++) {
        rgba[k][0] = px[k * 4 + (bgra ? 2 : 0)];
        rgba[k][1] = px[k * 4 + 1];
        rgba[k][2] = px[k * 4 + (bgra ? 0 : 2)];
        rgba[k][3] = px[k * 4 + 3];
    }
    return true;
}

bool rd_read_presented(void *dst, uint32_t *w, uint32_t *h)
{
    /* the window build presents the swapchain image and keeps no copy */
    if (!g_rd.hasDevice || !dst || s_window || rhi_swapchain_format() != RHI_FMT_UNKNOWN) {
        return false;
    }
    const size_t size = (size_t)g_rd.presentOutW * g_rd.presentOutH * 4;
    if (rd__prerotate_twin_pending()) {
        /* ICO_VK_FAKE_TRANSFORM: the turned twin read back and turned back,
         * the picture a turned swapchain's screen shows (rd_prerotate.c) */
        if (w) {
            *w = g_rd.presentOutW;
        }
        if (h) {
            *h = g_rd.presentOutH;
        }
        return rd__prerotate_twin_read(dst, size, g_rd.presentOutW, g_rd.presentOutH);
    }
    return rd__read_present(dst, size, w, h);
}

/* the output size in the settings and the pending settings (both, so a
 * pending rd_set_settings does not take it back at the next rd_begin_frame) */
static void setOutputSize(uint32_t width, uint32_t height)
{
    g_rd.settings.outputWidth = width;
    g_rd.settings.outputHeight = height;
    if (!g_rd.settingsPending) {
        g_rd.pendingSettings = g_rd.settings;
    }
    g_rd.pendingSettings.outputWidth = width;
    g_rd.pendingSettings.outputHeight = height;
}

typedef struct ResizeOutput {
    uint32_t w, h;
} ResizeOutput;

static void resizeOutputHere(void *arg)
{
    const ResizeOutput *r = arg;
    const uint32_t width = r->w, height = r->h;
    setOutputSize(width, height);
    if (g_rd.hasDevice && rhi_swapchain_format() != RHI_FMT_UNKNOWN) {
        rhi_resize_swapchain(width, height, g_rd.settings.vsync != 0);
    }
    /* a scene sized by the window (resolution "window", the
     * Enhanced flag) follows it at the next rd_begin_frame
     * (rd__apply_display recreates the targets if their scale changed; a
     * fixed scale or size never changes); one that is told its size
     * (rd_set_layout_size) follows the next settings instead */
    g_rd.settingsPending |= !rd__layout_size(NULL, NULL);
}

void rd_resize_output(uint32_t width, uint32_t height)
{
    if (!g_rd.inited || width == 0 || height == 0) {
        return;
    }
    /* on the render thread between pictures: the output size its presents
     * read and the swapchain its own (rd_thread.h) */
    ResizeOutput r = {width, height};
    if (!rd__render_call(resizeOutputHere, &r)) {
        resizeOutputHere(&r);
    }
}

/* The output follows the swapchain.  The backend rebuilds the

 * swapchain at the surface's size on its own (rhi_swapchain_size), and the
 * window's size event may come later or never (Android); an output size
 * other than the image's drew the picture and the movie's 4:3 box for the
 * wrong size (offset, scaled, cropped).  Called with an image acquired, so
 * the swapchain is not rebuilt again here (rd_resize_output would wait for
 * the GPU and destroy the image being drawn): only the settings change,
 * and the scene's targets follow at the next rd_begin_frame. */
static bool s_followed;
static uint32_t s_followW, s_followH;

void rd__output_follow_swapchain(void)
{
    uint32_t sw = 0, sh = 0;
    if (!g_rd.inited || !rhi_swapchain_size(&sw, &sh) || !sw || !sh) {
        return;
    }
    if (sw == g_rd.settings.outputWidth && sh == g_rd.settings.outputHeight) {
        return;
    }
    rd__log("output follows the swapchain %ux%u (was %ux%u)", sw, sh, g_rd.settings.outputWidth,
            g_rd.settings.outputHeight);
    setOutputSize(sw, sh);
    g_rd.settingsPending |= !rd__layout_size(NULL, NULL);
    s_followed = true;
    s_followW = sw;
    s_followH = sh;
}

static bool s_boxNoted;
static uint32_t s_boxOutW, s_boxOutH;
static RhiRect s_boxLast;

void rd__note_present_box(uint32_t outW, uint32_t outH, const RhiRect *box)
{
    s_boxNoted = true;
    s_boxOutW = outW;
    s_boxOutH = outH;
    s_boxLast = *box;
}

bool rd__last_present_box(uint32_t *outW, uint32_t *outH, RhiRect *box)
{
    if (!s_boxNoted) {
        return false;
    }
    *outW = s_boxOutW;
    *outH = s_boxOutH;
    *box = s_boxLast;
    return true;
}

bool rd_output_followed(uint32_t *w, uint32_t *h)
{
    if (!s_followed) {
        return false;
    }
    s_followed = false;
    if (w) {
        *w = s_followW;
    }
    if (h) {
        *h = s_followH;
    }
    return true;
}

#if ICO_DIAG179
/* issue 179's test build: the first screen's marker (rd.h
   rd_d179_marker), the build's own drawing in DISPLAY's top-left corner:
   two 8x8 blocks cleared through render passes whose area is the block
   alone (Vulkan: a CLEAR load clears the render area only), magenta then
   green, at each present while asked.  The check reads DISPLAY back
   (rd_read_display) and looks for them, whatever the game's own picture
   holds (black at a boot or a fade included).  Vulkan alone: elsewhere the
   area is ignored and a clear would take the whole target */
static volatile int s_d179Marker;

void rd_d179_marker(int on)
{
    s_d179Marker = on;
}

static void d179MarkerRecord(RhiCommandList cl, RdTargetRec *disp)
{
    if (!s_d179Marker || rhi_backend() != RHI_BACKEND_VULKAN || disp->tw < 2u * RD_D179_MARK ||
        disp->th < RD_D179_MARK) {
        return;
    }
    rd__transition(cl, disp->color, &disp->colorState, RHI_STATE_RENDER_TARGET);
    for (int k = 0; k < 2; k++) {
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = disp->color;
        p.color[0].load = RHI_LOAD_CLEAR;
        p.color[0].clear[0] = k == 0 ? 1.0f : 0.0f;
        p.color[0].clear[1] = k == 0 ? 0.0f : 1.0f;
        p.color[0].clear[2] = k == 0 ? 1.0f : 0.0f;
        p.color[0].clear[3] = 1.0f;
        p.color[0].store = RHI_STORE_STORE;
        p.colorCount = 1;
        p.width = disp->tw;
        p.height = disp->th;
        p.area = (RhiRect){(int32_t)(k * RD_D179_MARK), 0, RD_D179_MARK, RD_D179_MARK};
        rhi_cmd_begin_render_pass(cl, &p);
        rhi_cmd_end_render_pass(cl);
    }
}
#endif
