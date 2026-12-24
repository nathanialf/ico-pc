/*
 * port/game/video_options.c
 *
 * The display options (video_options.h).
 */
#include "video_options.h"
#include <stdio.h>
#include <string.h>
#include "config.h"

#define ASPECT_4_3 (4.0f / 3.0f)
#define ASPECT_16_9 (16.0f / 9.0f)
#define ASPECT_21_9 (64.0f / 27.0f)
#define ASPECT_32_9 (32.0f / 9.0f)
#define ASPECT_48_9 (48.0f / 9.0f)

static IcoVideoOptions s_opt; /* what the menu shows and the file keeps */

/* what the window and the game draw with: s_opt, but for a choice still
   waiting for the player to stop (ico_video_choose) */
static IcoVideoOptions s_live;

static struct {
    int pending;      /* s_opt holds a choice s_live does not have yet */
    int windowMode;   /* one of the choices was the Window mode row's */
    int started;      /* since is the tick after the last choice */
    int ticked;       /* a window settles the choices (ico_video_settle_tick) */
    unsigned choices; /* the presses since the last apply */
    int said;         /* the last line's answer, 1 more than it (0: none yet) */
    uint64_t since;
} s_settle;

/* The display states this renderer was in, each as its settings and the
   window's size folded: going back to one makes its targets again and
   nothing else, whatever the machine is busy with.  The oldest gives way. */
#define SEEN_MAX 32
static uint64_t s_seen[SEEN_MAX];
static unsigned s_seenN;

static int s_read;

static unsigned s_serial;

static int s_winW, s_winH;

/* The mobile rules (a 60 a second frame rate default, and
   Enhanced's resolution "auto"); the build's, or a test's
   (ico_video_set_android) */
#if defined(__ANDROID__) || defined(ICO_IOS)
static int s_android = 1;
#else
static int s_android = 0;
#endif

/* Resolution "auto"'s scene scale in force (0: the window's) */
static int s_autoScale;

static void set_preset(IcoVideoOptions *o, int preset, int android);

void ico_video_set_android(int android)
{
    s_android = android != 0;
}

int ico_video_android(void)
{
    return s_android;
}

void ico_video_set_auto_scale(int scale)
{
    s_autoScale = scale > 0 ? scale : 0;
}

int ico_video_auto_scale(void)
{
    return s_autoScale;
}

int ico_video_default_framerate(int android)
{
    /* "uncapped"; 60 on Android, where every present is a full replay on
       the one thread that also runs the game */
    return android ? 60 : ICO_FRAMERATE_UNCAPPED;
}

void ico_video_defaults_for(IcoVideoOptions *o, int android)
{
    memset(o, 0, sizeof(*o));
    set_preset(o, ICO_VIDEO_ORIGINAL, android);
    o->vsync = 1;
    o->framerate = ico_video_default_framerate(android);
    o->crt = 0;
    o->crtMode = ICO_CRT_CONSUMER;
    o->crtStrength = 1.0f;
    o->crtScanlines = o->crtMask = o->crtHalation = o->crtBloom = o->crtCurvature = -1.0f;
    o->toneGamma = o->toneBrightness = o->toneContrast = o->toneSaturation = ICO_TONE_DEFAULT;
    o->texturePack = 1;
    o->dumpTextures = 0;
    o->modelPack = 1;
    o->dumpModels = 0;
    o->showFps = 0;
    o->downsample = ICO_DOWNSAMPLE_OFF;
    o->upscale = ICO_UPSCALE_OFF;
    o->upscaleSharpness = ICO_UPSCALE_SHARPNESS_DEFAULT;
    o->upscaleQuality = ICO_UPSCALE_Q_NATIVE;
    o->texturePackBudgetMb = ICO_TEXPACK_BUDGET_DEFAULT;
    o->texturePackPrecache = 1;
    o->texturePackCacheMb = 0;
    o->effectGlow = 1;
    o->effectDepthOfField = 1;
    o->effectSoftening = 1;
    o->effectMotionBlur = 1;
    o->effectMotionBlurSmooth = 0;
    o->effectMotionBlurStrength = ICO_MOTION_BLUR_STRENGTH_MAX;
    o->effectGlowSmooth = 0;
    o->effectFog = 1;
    o->effectCinematicBars = 1;
    o->effectsDepth = 1;
}

void ico_video_defaults(IcoVideoOptions *o)
{
    ico_video_defaults_for(o, s_android);
}

static int lower_eq(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        char c = *a >= 'A' && *a <= 'Z' ? (char)(*a - 'A' + 'a') : *a;

        if (c != *b) {
            return 0;
        }
    }
    return *a == 0 && *b == 0;
}

int ico_video_parse_resolution(const char *s, IcoVideoOptions *o)
{
    unsigned w = 0, h = 0, n = 0;
    char tail = 0;

    if (s == NULL) {
        return -1;
    }
    if (lower_eq(s, "window")) {
        o->resW = o->resH = o->resScale = 0;
        return 0;
    }
    if (lower_eq(s, "auto")) {
        o->resW = o->resH = 0;
        o->resScale = ICO_RES_AUTO;
        return 0;
    }
    if (sscanf(s, "%ux%u%c", &w, &h, &tail) == 2 && w >= 64 && h >= 64 && w <= 7680 && h <= 4320) {
        o->resW = (int)w;
        o->resH = (int)h;
        o->resScale = 0;
        return 0;
    }
    if (sscanf(s, "%u%c%c", &n, &tail, &tail) == 2 && (tail == 'x' || tail == 'X') && n >= 1 &&
        n <= ICO_RES_SCALE_MAX) {
        o->resW = o->resH = 0;
        o->resScale = (int)n;
        return 0;
    }
    return -1;
}

static const char *const kAspect[] = {"4:3", "16:10", "16:9", "21:9", "32:9", "48:9", "auto"};

static const char *const kWindowMode[] = {"windowed", "borderless", "fullscreen"};
static const char *const kFilter[] = {"original", "trilinear", "anisotropic"};

static const char *const kDownsample[ICO_DOWNSAMPLE_COUNT] = {"off", "box"};

int ico_video_parse_downsample(const char *s, int *ds)
{
    for (int i = 0; i < ICO_DOWNSAMPLE_COUNT; i++) {
        if (lower_eq(s, kDownsample[i])) {
            *ds = i;
            return 0;
        }
    }
    return -1;
}

const char *ico_video_downsample_name(int ds)
{
    return ds >= 0 && ds < ICO_DOWNSAMPLE_COUNT ? kDownsample[ds] : kDownsample[ICO_DOWNSAMPLE_OFF];
}

static const char *const kUpscale[ICO_UPSCALE_COUNT] = {"off", "fsr1", "fsr3"};

int ico_video_parse_upscale(const char *s, int *up)
{
    for (int i = 0; i < ICO_UPSCALE_COUNT; i++) {
        if (lower_eq(s, kUpscale[i])) {
            *up = i;
            return 0;
        }
    }
    return -1;
}

const char *ico_video_upscale_name(int up)
{
    return up >= 0 && up < ICO_UPSCALE_COUNT ? kUpscale[up] : kUpscale[ICO_UPSCALE_OFF];
}

int ico_video_upscale_sharpness_clamp(int v)
{
    return v < 0 ? 0 : v > 100 ? 100 : v;
}

static const char *const kUpscaleQuality[ICO_UPSCALE_Q_COUNT] = {"native", "quality", "balanced",
                                                                 "performance"};

int ico_video_parse_upscale_quality(const char *s, int *q)
{
    for (int i = 0; s && i < ICO_UPSCALE_Q_COUNT; i++) {
        if (lower_eq(s, kUpscaleQuality[i])) {
            *q = i;
            return 0;
        }
    }
    return -1;
}

const char *ico_video_upscale_quality_name(int q)
{
    return q >= 0 && q < ICO_UPSCALE_Q_COUNT ? kUpscaleQuality[q]
                                             : kUpscaleQuality[ICO_UPSCALE_Q_NATIVE];
}

static const char *const kAntiAlias[ICO_AA_COUNT] = {"off",   "ssaa2", "ssaa4",
                                                     "msaa2", "msaa4", "msaa8"};

int ico_video_parse_anti_alias(const char *s, int *aa)
{
    for (int i = 0; s && i < ICO_AA_COUNT; i++) {
        if (lower_eq(s, kAntiAlias[i])) {
            *aa = i;
            return 0;
        }
    }
    return -1;
}

const char *ico_video_anti_alias_name(int aa)
{
    return aa >= 0 && aa < ICO_AA_COUNT ? kAntiAlias[aa] : kAntiAlias[ICO_AA_OFF];
}

static const char *const kCrtMode[ICO_CRT_MODES] = {"scanlines", "consumer", "trinitron", "pvm",
                                                    "shadow"};

int ico_video_parse_crt_mode(const char *s, int *mode)
{
    for (int i = 0; s && i < ICO_CRT_MODES; i++) {
        if (lower_eq(s, kCrtMode[i])) {
            *mode = i;
            return 0;
        }
    }
    return -1;
}

const char *ico_video_crt_mode_name(int mode)
{
    return mode >= 0 && mode < ICO_CRT_MODES ? kCrtMode[mode] : kCrtMode[ICO_CRT_CONSUMER];
}

/* an override: < 0 (or not a number) is "the mode's", else at most hi */
static float crt_override(float v, float hi)
{
    if (!(v >= 0.0f)) {
        return -1.0f;
    }
    return v > hi ? hi : v;
}

int ico_video_parse_aspect(const char *s, int *aspect)
{
    for (int i = 0; s && i < ICO_ASPECT_COUNT; i++) {
        if (lower_eq(s, kAspect[i])) {
            *aspect = i;
            return 0;
        }
    }
    return -1;
}

int ico_video_parse_window_mode(const char *s, int *mode)
{
    for (int i = 0; s && i < ICO_WINDOW_COUNT; i++) {
        if (lower_eq(s, kWindowMode[i])) {
            *mode = i;
            return 0;
        }
    }
    return -1;
}

const char *ico_video_window_mode_name(int mode)
{
    return mode >= 0 && mode < ICO_WINDOW_COUNT ? kWindowMode[mode] : kWindowMode[0];
}

int ico_video_parse_filter(const char *s, int *filter)
{
    for (int i = 0; s && i < 3; i++) {
        if (lower_eq(s, kFilter[i])) {
            *filter = i;
            return 0;
        }
    }
    return -1;
}

#define FRAMERATE_MIN 30
#define FRAMERATE_MAX 1000

int ico_video_parse_framerate(const char *s, int *framerate)
{
    unsigned n = 0;
    char tail = 0;

    if (s == NULL) {
        return -1;
    }
    if (lower_eq(s, "original")) {
        *framerate = ICO_FRAMERATE_ORIGINAL;
        return 0;
    }
    if (lower_eq(s, "uncapped")) {
        *framerate = ICO_FRAMERATE_UNCAPPED;
        return 0;
    }
    if (sscanf(s, "%u%c", &n, &tail) == 1 && n >= FRAMERATE_MIN && n <= FRAMERATE_MAX) {
        *framerate = (int)n;
        return 0;
    }
    return -1;
}

const char *ico_video_framerate_name(int framerate, char *buf, unsigned size)
{
    if (framerate == ICO_FRAMERATE_ORIGINAL) {
        snprintf(buf, size, "original");
    } else if (framerate > 0) {
        snprintf(buf, size, "%d", framerate);
    } else {
        snprintf(buf, size, "uncapped");
    }
    return buf;
}

const char *ico_video_aspect_name(int aspect)
{
    return aspect >= 0 && aspect < ICO_ASPECT_COUNT ? kAspect[aspect] : kAspect[0];
}

const char *ico_video_filter_name(int filter)
{
    return filter >= 0 && filter < 3 ? kFilter[filter] : kFilter[0];
}

int ico_video_preset_rows(const IcoVideoOptions *o)
{
    if (o->resW != 0 || o->resH != 0) {
        return ICO_VIDEO_CUSTOM;
    }
    if (o->resScale == 1 && o->aspect == ICO_ASPECT_4_3 && o->filter == ICO_FILTER_ORIGINAL &&
        !o->fullHeight) {
        return ICO_VIDEO_ORIGINAL;
    }
    /* Enhanced's resolution: the window's; on Android a saved Enhanced with
       "auto" (a file written while the preset chose Auto there, v0.9.x) is
       still Enhanced, so the player keeps the preset's name */
    if ((o->resScale == 0 || (s_android && o->resScale == ICO_RES_AUTO)) &&
        o->aspect == ICO_ASPECT_AUTO && o->filter == ICO_FILTER_ANISOTROPIC && o->fullHeight) {
        return ICO_VIDEO_ENHANCED;
    }
    return ICO_VIDEO_CUSTOM;
}

/* the rows and Glow between frames together: Original is Original with
   the game's own glow, Enhanced is Enhanced with the Smooth glow, any other
   mix is Custom */
int ico_video_preset(const IcoVideoOptions *o)
{
    const int p = ico_video_preset_rows(o);

    if ((p == ICO_VIDEO_ORIGINAL && o->effectGlowSmooth) ||
        (p == ICO_VIDEO_ENHANCED && !o->effectGlowSmooth)) {
        return ICO_VIDEO_CUSTOM;
    }
    return p;
}

static void set_preset(IcoVideoOptions *o, int preset, int android)
{
    if (preset == ICO_VIDEO_ORIGINAL) {
        /* the PS2 picture: 1x, 4:3, original filtering, half height */
        o->resW = o->resH = 0;
        o->resScale = 1;
        o->aspect = ICO_ASPECT_4_3;
        o->filter = ICO_FILTER_ORIGINAL;
        o->fullHeight = 0;
        /* the PS2 picture has no anti-aliasing, and its frame's shape */
        o->antiAlias = ICO_AA_OFF;
        o->fullPixel = 0;
        o->effectGlowSmooth = 0;
    } else if (preset == ICO_VIDEO_ENHANCED) {
        /* the window's size on every platform (Android included: Auto, the
           size lowered while the phone falls behind, is a choice the player
           makes in the Resolution row, never the preset's: a picture that
           changes size on its own confuses more than it helps), its aspect,
           anisotropic, full height */
        (void)android;
        o->resW = o->resH = 0;
        o->resScale = 0;
        o->aspect = ICO_ASPECT_AUTO;
        o->filter = ICO_FILTER_ANISOTROPIC;
        o->fullHeight = 1;
        /* the window's own pixels (rd_present.c rd__apply_display) */
        o->fullPixel = 1;
        /* the glow made again for every frame shown (the Effects page's
           Glow between frames) */
        o->effectGlowSmooth = 1;
    }
}

void ico_video_set_preset(IcoVideoOptions *o, int preset)
{
    set_preset(o, preset, s_android);
}

const char *ico_video_preset_name(int preset)
{
    return preset == ICO_VIDEO_ORIGINAL ? "original"
                                        : (preset == ICO_VIDEO_ENHANCED ? "enhanced" : "custom");
}

const char *ico_video_resolution_name(const IcoVideoOptions *o, char *buf, unsigned size)
{
    if (o->resScale == ICO_RES_AUTO) {
        snprintf(buf, size, "auto");
    } else if (o->resScale > 0) {
        snprintf(buf, size, "%dx", o->resScale);
    } else if (o->resW > 0 && o->resH > 0) {
        snprintf(buf, size, "%dx%d", o->resW, o->resH);
    } else {
        snprintf(buf, size, "window");
    }
    return buf;
}

static void sanitize(IcoVideoOptions *o)
{
    IcoVideoOptions d;

    ico_video_defaults(&d);
    if (o->aspect < 0 || o->aspect >= ICO_ASPECT_COUNT) {
        o->aspect = d.aspect;
    }
    if (o->filter < 0 || o->filter > ICO_FILTER_ANISOTROPIC) {
        o->filter = d.filter;
    }
    if (o->resScale == ICO_RES_AUTO) {
        o->resW = o->resH = 0;
    } else if (o->resScale < 0 || o->resScale > ICO_RES_SCALE_MAX || o->resW < 0 || o->resH < 0) {
        o->resScale = o->resW = o->resH = 0;
    }
    if (o->windowMode < 0 || o->windowMode >= ICO_WINDOW_COUNT) {
        o->windowMode = d.windowMode;
    }
    o->vsync = o->vsync != 0;
    o->fullHeight = o->fullHeight != 0;
    o->fullPixel = o->fullPixel != 0;
    if (o->antiAlias < 0 || o->antiAlias >= ICO_AA_COUNT) {
        o->antiAlias = ICO_AA_OFF;
    }
    if (o->framerate != ICO_FRAMERATE_ORIGINAL && o->framerate != ICO_FRAMERATE_UNCAPPED &&
        (o->framerate < FRAMERATE_MIN || o->framerate > FRAMERATE_MAX)) {
        o->framerate = d.framerate;
    }
    o->crt = o->crt != 0;
    if (o->crtMode < 0 || o->crtMode >= ICO_CRT_MODES) {
        o->crtMode = d.crtMode;
    }
    if (!(o->crtStrength >= 0.0f)) {
        o->crtStrength = 0.0f;
    } else if (o->crtStrength > 1.0f) {
        o->crtStrength = 1.0f;
    }
    o->crtScanlines = crt_override(o->crtScanlines, 1.0f);
    o->crtMask = crt_override(o->crtMask, 1.0f);
    o->crtHalation = crt_override(o->crtHalation, 1.0f);
    o->crtBloom = crt_override(o->crtBloom, 1.0f);
    o->crtCurvature = crt_override(o->crtCurvature, 0.25f);
    o->toneGamma = ico_video_tone_clamp(o->toneGamma);
    o->toneBrightness = ico_video_tone_clamp(o->toneBrightness);
    o->toneContrast = ico_video_tone_clamp(o->toneContrast);
    o->toneSaturation = ico_video_tone_clamp(o->toneSaturation);
    o->texturePack = o->texturePack != 0;
    o->dumpTextures = o->dumpTextures != 0;
    o->modelPack = o->modelPack != 0;
    o->dumpModels = o->dumpModels != 0;
    o->showFps = o->showFps != 0;
    if (o->downsample < 0 || o->downsample >= ICO_DOWNSAMPLE_COUNT) {
        o->downsample = ICO_DOWNSAMPLE_OFF;
    }
    if (o->upscale < 0 || o->upscale >= ICO_UPSCALE_COUNT) {
        o->upscale = ICO_UPSCALE_OFF;
    }
    o->upscaleSharpness = ico_video_upscale_sharpness_clamp(o->upscaleSharpness);
    if (o->upscaleQuality < 0 || o->upscaleQuality >= ICO_UPSCALE_Q_COUNT) {
        o->upscaleQuality = ICO_UPSCALE_Q_NATIVE;
    }
    if (o->texturePackBudgetMb < ICO_TEXPACK_BUDGET_MIN) {
        o->texturePackBudgetMb = ICO_TEXPACK_BUDGET_MIN;
    } else if (o->texturePackBudgetMb > ICO_TEXPACK_BUDGET_MAX) {
        o->texturePackBudgetMb = ICO_TEXPACK_BUDGET_MAX;
    }
    o->texturePackPrecache = o->texturePackPrecache != 0;
    if (o->texturePackCacheMb < 0) {
        o->texturePackCacheMb = 0;
    } else if (o->texturePackCacheMb > 0 && o->texturePackCacheMb < ICO_TEXPACK_CACHE_MIN) {
        o->texturePackCacheMb = ICO_TEXPACK_CACHE_MIN;
    } else if (o->texturePackCacheMb > ICO_TEXPACK_CACHE_MAX) {
        o->texturePackCacheMb = ICO_TEXPACK_CACHE_MAX;
    }
    o->effectGlow = !!o->effectGlow;
    o->effectDepthOfField = !!o->effectDepthOfField;
    o->effectSoftening = !!o->effectSoftening;
    o->effectMotionBlur = !!o->effectMotionBlur;
    o->effectMotionBlurSmooth = !!o->effectMotionBlurSmooth;
    o->effectMotionBlurStrength = ico_video_motion_blur_strength_clamp(o->effectMotionBlurStrength);
    o->effectGlowSmooth = !!o->effectGlowSmooth;
    o->effectFog = !!o->effectFog;
    o->effectCinematicBars = !!o->effectCinematicBars;
    o->effectsDepth = !!o->effectsDepth;
}

/* the Effects page's rows that are off, whatever the preset: a room's look
   without one of them reads as a drawing fault in a report (issue 243's grey
   sky was Glow).  Said at the start and when the set changes */
static void note_effects_off(const IcoVideoOptions *o)
{
    const struct {
        int on;
        const char *name;
    } fx[6] = {{o->effectGlow, "glow"},
               {o->effectDepthOfField, "depth of field"},
               {o->effectSoftening, "screen softening"},
               {o->effectMotionBlur, "motion blur"},
               {o->effectFog, "fog"},
               {o->effectCinematicBars, "cinematic bars"}};

    static int s_said = -1;
    char text[128] = "";
    int off = 0;

    for (int i = 0; i < 6; i++) {
        if (!fx[i].on) {
            snprintf(text + strlen(text), sizeof(text) - strlen(text), "%s%s", off ? ", " : "",
                     fx[i].name);
            off |= 1 << i;
        }
    }
    if (off != s_said) {
        s_said = off;
        fprintf(stderr, "video: effects switched off: %s\n", off ? text : "none");
    }
}

static void read_config(void)
{
    IcoVideoOptions o;
    const char *s;
    int preset;
    int glowKey; /* effect_glow_mode is in the file */

    ico_video_defaults(&o);
    /* no key: Enhanced's resolution, the window's size on every platform */
    {
        const char *dres = "window";

        if (ico_video_parse_resolution(ico_config_get_string("video.resolution", dres), &o) != 0) {
            ico_video_parse_resolution(dres, &o);
            fprintf(stderr, "video: resolution not understood; \"%s\" used\n", dres);
        }
    }
    if (ico_video_parse_aspect(ico_config_get_string("video.aspect", "4:3"), &o.aspect) != 0) {
        fprintf(stderr, "video: aspect not understood; \"4:3\" used\n");
    }
    if (ico_video_parse_filter(ico_config_get_string("video.texture_filter", "original"),
                               &o.filter) != 0) {
        fprintf(stderr, "video: texture_filter not understood; \"original\" used\n");
    }
    {
        /* window_mode when it is a mode, else the fullscreen bool (a file
           without window_mode: the bool alone) */
        const char *wm = ico_config_get_string("video.window_mode", "");

        if (wm[0] == '\0') {
            o.windowMode = ico_config_get_bool("video.fullscreen", 0) ? ICO_WINDOW_FULLSCREEN
                                                                      : ICO_WINDOW_WINDOWED;
        } else if (ico_video_parse_window_mode(wm, &o.windowMode) != 0) {
            o.windowMode = ICO_WINDOW_WINDOWED;
            fprintf(stderr, "video: window_mode not understood; \"windowed\" used\n");
        }
    }
    o.vsync = ico_config_get_bool("video.vsync", 1) != 0;
    o.fullHeight = ico_config_get_bool("video.full_height", 0) != 0;
    o.fullPixel = ico_config_get_bool("video.full_pixel", 0) != 0;
    if (ico_video_parse_anti_alias(ico_config_get_string("video.anti_aliasing", "off"),
                                   &o.antiAlias) != 0) {
        o.antiAlias = ICO_AA_OFF;
        fprintf(stderr, "video: anti_aliasing not understood; \"off\" used\n");
    }
    {
        /* no key: the default (60 on Android, else "uncapped") */
        char dfr[16];

        ico_video_framerate_name(ico_video_default_framerate(s_android), dfr, sizeof(dfr));
        if (ico_video_parse_framerate(ico_config_get_string("video.framerate", dfr),
                                      &o.framerate) != 0) {
            o.framerate = ico_video_default_framerate(s_android);
            fprintf(stderr, "video: framerate not understood; \"%s\" used\n", dfr);
        }
    }
    /* the CRT filter */
    o.crt = ico_config_get_bool("video.crt", 0) != 0;
    if (ico_video_parse_crt_mode(ico_config_get_string("video.crt_mode", "consumer"), &o.crtMode) !=
        0) {
        fprintf(stderr, "video: crt_mode not understood; \"consumer\" used\n");
    }
    o.crtStrength = (float)ico_config_get_float("video.crt_strength", 1.0);
    o.crtScanlines = (float)ico_config_get_float("video.crt_scanlines", -1.0);
    o.crtMask = (float)ico_config_get_float("video.crt_mask", -1.0);
    o.crtHalation = (float)ico_config_get_float("video.crt_halation", -1.0);
    o.crtBloom = (float)ico_config_get_float("video.crt_bloom", -1.0);
    o.crtCurvature = (float)ico_config_get_float("video.crt_curvature", -1.0);
    /* the colour adjustment: no key (a file from before the rows) is 50, the
       game's own picture; a value outside 1..100 (or not a number, which
       the reader gives as the default) is clamped and said */
    {
        static const char *const keys[4] = {"video.gamma", "video.brightness", "video.contrast",
                                            "video.saturation"};
        int *const dst[4] = {&o.toneGamma, &o.toneBrightness, &o.toneContrast, &o.toneSaturation};

        for (int i = 0; i < 4; i++) {
            const long long v = ico_config_get_int(keys[i], ICO_TONE_DEFAULT);

            *dst[i] = ico_video_tone_clamp(v < -1000 ? -1000 : v > 1000 ? 1000 : (int)v);
            if ((long long)*dst[i] != v) {
                fprintf(stderr, "video: %s %lld is not %d..%d; %d used\n", keys[i] + 6, v,
                        ICO_TONE_MIN, ICO_TONE_MAX, *dst[i]);
            }
        }
    }
    /* texture packs */
    o.texturePack = ico_config_get_bool("video.texture_pack", 1) != 0;
    o.dumpTextures = ico_config_get_bool("video.dump_textures", 0) != 0;
    o.modelPack = ico_config_get_bool("video.model_pack", 1) != 0;
    o.dumpModels = ico_config_get_bool("video.dump_models", 0) != 0;
    o.showFps = ico_config_get_bool("video.show_fps", 0) != 0;
    if (ico_video_parse_downsample(ico_config_get_string("video.downsample", "off"),
                                   &o.downsample) != 0) {
        o.downsample = ICO_DOWNSAMPLE_OFF;
        fprintf(stderr, "video: downsample not understood; \"off\" used\n");
    }
    {
        const int r =
            ico_video_parse_upscale(ico_config_get_string("video.upscaling", "off"), &o.upscale);
        if (r != 0) {
            o.upscale = ICO_UPSCALE_OFF;
            fprintf(stderr, "video: upscaling not understood; \"off\" used\n");
        }
        if (ico_video_parse_upscale_quality(
                ico_config_get_string("video.upscaling_quality", "native"), &o.upscaleQuality) !=
            0) {
            o.upscaleQuality = ICO_UPSCALE_Q_NATIVE;
            fprintf(stderr, "video: upscaling_quality not understood; \"native\" used\n");
        }
        const long long v =
            ico_config_get_int("video.upscaling_sharpness", ICO_UPSCALE_SHARPNESS_DEFAULT);
        o.upscaleSharpness = ico_video_upscale_sharpness_clamp(v < -1000  ? -1000
                                                               : v > 1000 ? 1000
                                                                          : (int)v);
        if ((long long)o.upscaleSharpness != v) {
            fprintf(stderr, "video: upscaling_sharpness %lld is not 0..100; %d used\n", v,
                    o.upscaleSharpness);
        }
    }
    {
        long long mb =
            ico_config_get_int("video.texture_pack_budget_mb", ICO_TEXPACK_BUDGET_DEFAULT);
        if (mb < ICO_TEXPACK_BUDGET_MIN || mb > ICO_TEXPACK_BUDGET_MAX) {
            fprintf(stderr, "video: texture_pack_budget_mb %lld outside %d..%d; clamped\n", mb,
                    ICO_TEXPACK_BUDGET_MIN, ICO_TEXPACK_BUDGET_MAX);
            mb = mb < ICO_TEXPACK_BUDGET_MIN ? ICO_TEXPACK_BUDGET_MIN : ICO_TEXPACK_BUDGET_MAX;
        }
        o.texturePackBudgetMb = (int)mb;
    }
    o.texturePackPrecache = ico_config_get_bool("video.texture_pack_precache", 1) != 0;
    {
        /* 0: half the computer's memory (texpack.c) */
        long long mb = ico_config_get_int("video.texture_pack_cache_mb", 0);
        if (mb != 0 && (mb < ICO_TEXPACK_CACHE_MIN || mb > ICO_TEXPACK_CACHE_MAX)) {
            fprintf(stderr, "video: texture_pack_cache_mb %lld is not 0 or %d..%d; clamped\n", mb,
                    ICO_TEXPACK_CACHE_MIN, ICO_TEXPACK_CACHE_MAX);
            mb = mb < ICO_TEXPACK_CACHE_MIN ? ICO_TEXPACK_CACHE_MIN : ICO_TEXPACK_CACHE_MAX;
        }
        o.texturePackCacheMb = (int)mb;
    }
    /* the effects */
    o.effectGlow = ico_config_get_bool("video.effect_glow", 1);
    o.effectDepthOfField = ico_config_get_bool("video.effect_depth_of_field", 1);
    o.effectSoftening = ico_config_get_bool("video.effect_softening", 1);
    o.effectMotionBlur = ico_config_get_bool("video.effect_motion_blur", 1);
    /* no key (a file from before the choice): Original, as before */
    if (ico_video_parse_motion_blur_mode(
            ico_config_get_string("video.effect_motion_blur_mode", "original"),
            &o.effectMotionBlurSmooth) != 0) {
        o.effectMotionBlurSmooth = 0;
        fprintf(stderr, "video: effect_motion_blur_mode not understood; \"original\" used\n");
    }
    {
        /* no key (a file from before the row): 100, the game's own */
        const long long v =
            ico_config_get_int("video.effect_motion_blur_strength", ICO_MOTION_BLUR_STRENGTH_MAX);
        o.effectMotionBlurStrength = ico_video_motion_blur_strength_clamp(v < -1000  ? -1000
                                                                          : v > 1000 ? 1000
                                                                                     : (int)v);
        if ((long long)o.effectMotionBlurStrength != v) {
            fprintf(stderr,
                    "video: effect_motion_blur_strength %lld is not 10..100 in tens; %d used\n", v,
                    o.effectMotionBlurStrength);
        }
    }
    o.effectFog = ico_config_get_bool("video.effect_fog", 1);
    o.effectCinematicBars = ico_config_get_bool("video.effect_cinematic_bars", 1);
    /* the depth handed to an effects program (ReShade) */
    o.effectsDepth = ico_config_get_bool("video.effects_depth", 1);
    /* Glow between frames: an explicit key wins; no key (a file from before
       the row) takes the Enhanced rows' Smooth below, once the preset is
       settled */
    {
        const char *gm = ico_config_get_string("video.effect_glow_mode", "");

        glowKey = gm != NULL && gm[0] != '\0';
        if (glowKey && ico_video_parse_motion_blur_mode(gm, &o.effectGlowSmooth) != 0) {
            o.effectGlowSmooth = 0;
            fprintf(stderr, "video: effect_glow_mode not understood; \"original\" used\n");
        }
    }
    /* the preset is a shortcut over the four rows: only "enhanced" and
       "custom" take them as written; "original", no key, or anything else
       (a misspelling) is the PS2 picture whatever they say */
    s = ico_config_get_string("video.preset", "original");
    if (s == NULL || !(lower_eq(s, "enhanced") || lower_eq(s, "custom"))) {
        const int fullPixel = o.fullPixel;         /* a saved Full pixel is kept */
        const int glowSmooth = o.effectGlowSmooth; /* so is a saved glow mode */

        ico_video_set_preset(&o, ICO_VIDEO_ORIGINAL);
        o.fullPixel = fullPixel;
        o.effectGlowSmooth = glowSmooth;
    }
    if (!glowKey) {
        o.effectGlowSmooth = ico_video_preset_rows(&o) == ICO_VIDEO_ENHANCED;
        fprintf(stderr, "video: effect_glow_mode not in the file: %s\n",
                o.effectGlowSmooth ? "smooth (the Enhanced preset)" : "original");
    }
    /* Full pixel without its key (a new config, or one from before the
       option was saved): on under the Enhanced rows, off otherwise; a saved
       value is kept as it is */
    if (ico_config_get_bool("video.full_pixel", 0) != ico_config_get_bool("video.full_pixel", 1)) {
        o.fullPixel = ico_video_preset_rows(&o) == ICO_VIDEO_ENHANCED;
    }
    sanitize(&o);
    s_opt = s_live = o;
    s_settle.pending = s_settle.windowMode = 0;
    s_settle.choices = 0;
    s_read = 1;
    s_serial++;
    preset = ico_video_preset(&o);
    if (preset != ICO_VIDEO_ORIGINAL) {
        char res[32], fr[16];

        fprintf(stderr,
                "video: %s preset: resolution %s, aspect %s, texture filter %s, %s "
                "height, framerate %s, motion blur %s, glow %s\n",
                preset == ICO_VIDEO_ENHANCED ? "Enhanced" : "Custom",
                ico_video_resolution_name(&o, res, sizeof(res)), ico_video_aspect_name(o.aspect),
                ico_video_filter_name(o.filter), o.fullHeight ? "full" : "half",
                ico_video_framerate_name(o.framerate, fr, sizeof(fr)),
                ico_video_motion_blur_name(&o), ico_video_glow_name(&o));
    } else if (!o.effectMotionBlur || o.effectMotionBlurSmooth) {
        /* the Original preset's line is the window's; a motion blur that
           is not the game's own is named here too */
        fprintf(stderr, "video: Original preset, motion blur %s\n", ico_video_motion_blur_name(&o));
    }
    note_effects_off(&o);
}

void ico_video_get(IcoVideoOptions *o)
{
    if (!s_read) {
        read_config();
    }
    *o = s_opt;
}

void ico_video_in_force(IcoVideoOptions *o)
{
    if (!s_read) {
        read_config();
    }
    *o = s_live;
}

void ico_video_set(const IcoVideoOptions *o)
{
    s_opt = *o;
    sanitize(&s_opt);
    s_live = s_opt;
    s_settle.pending = s_settle.windowMode = 0;
    s_settle.choices = 0;
    s_read = 1;
    s_serial++;
    note_effects_off(&s_live);
}

void ico_video_choose(const IcoVideoOptions *o, int windowMode)
{
    if (!s_read) {
        read_config();
    }
    s_opt = *o;
    sanitize(&s_opt);
    s_settle.pending = 1;
    s_settle.windowMode |= windowMode != 0;
    s_settle.started = 0;
    s_settle.choices++;
    if (!s_settle.ticked) {
        ico_video_settle_now(); /* no window (the headless build): at once */
    }
}

int ico_video_pending(void)
{
    return s_settle.pending;
}

int ico_video_window_mode_chosen(void)
{
    return s_settle.pending && s_settle.windowMode ? s_opt.windowMode : -1;
}

void ico_video_settle_now(void)
{
    if (!s_settle.pending) {
        return;
    }
    const IcoVideoOptions o = s_opt;
    const unsigned choices = s_settle.choices;
    /* the Window mode row's choice is asked of the window even when the
       option already said so (a request the system refused before) */
    const int same = !s_settle.windowMode && memcmp(&s_opt, &s_live, sizeof(s_opt)) == 0;

    if (same) {
        s_settle.pending = 0;
        s_settle.choices = 0;
    } else {
        ico_video_set(&o);
    }
    if (choices > 1) {
        fprintf(stderr, "video: %u presses on the display rows, %s\n", choices,
                same ? "back on the settings in force: nothing to apply" : "applied as one");
    }
}

/* what a display change's cost depends on, of o at the window's size */
static uint64_t state_of(const IcoVideoOptions *o)
{
    const int v[] = {o->resW,
                     o->resH,
                     o->resScale,
                     o->aspect,
                     o->filter,
                     o->fullHeight,
                     o->fullPixel,
                     o->antiAlias,
                     o->downsample,
                     o->upscale,
                     o->upscaleQuality,
                     o->crt && o->crtStrength > 0.0f,
                     s_autoScale,
                     s_winW,
                     s_winH,
                     ico_video_preset_rows(o)};
    uint64_t h = 14695981039346656037ull; /* FNV-1a 64's basis */

    for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); i++) {
        h = (h ^ (uint64_t)(uint32_t)v[i]) * 1099511628211ull;
    }
    return h != 0 ? h : 1;
}

static int seen(uint64_t state)
{
    for (unsigned i = 0; i < SEEN_MAX; i++) {
        if (s_seen[i] == state) {
            return 1;
        }
    }
    return 0;
}

void ico_video_change_took(double ms)
{
    if (ms < 0.0) {
        /* no change made on this renderer: the settings in force are the only
           ones it was in (the next tick notes them) */
        memset(s_seen, 0, sizeof(s_seen));
        s_seenN = 0;
    }
}

/* whether the waiting choice is in force at the press: a state seen before;
   not the Window mode row's, whose change is the system's */
static int choice_quick(void)
{
    const int quick = !s_settle.windowMode && seen(state_of(&s_opt));

    if (s_settle.said != quick + 1) {
        s_settle.said = quick + 1;
        fprintf(stderr, "video: a display row pressed: %s\n",
                quick ? "in force at the press (this setting was in force before in this run, "
                        "nothing to prepare)"
                      : "in force once the presses stop (a setting not prepared yet)");
    }
    return quick;
}

void ico_video_settle_tick(uint64_t nowMs)
{
    s_settle.ticked = 1;
    if (!s_read) {
        read_config();
    }
    {
        /* the state in force was applied at the last pump and drawn since */
        const uint64_t now = state_of(&s_live);

        if (!seen(now)) {
            s_seen[s_seenN++ % SEEN_MAX] = now;
        }
    }
    if (!s_settle.pending) {
        return;
    }
    if (!s_settle.started) {
        s_settle.started = 1;
        s_settle.since = nowMs;
        if (choice_quick()) {
            ico_video_settle_now();
        }
    } else if (nowMs - s_settle.since >= ICO_VIDEO_SETTLE_MS) {
        ico_video_settle_now();
    }
}

unsigned ico_video_serial(void)
{
    if (!s_read) {
        read_config();
    }
    return s_serial;
}

int ico_video_save(void)
{
    IcoVideoOptions o;
    char res[32], fr[16];
    int r = 0;

    ico_video_get(&o);
    /* "original" only when the rows are the PS2's (an older build reads the
       rest as Enhanced with these rows: the same picture) */
    r |= ico_config_set_string(
        "video.preset", ico_video_preset(&o) == ICO_VIDEO_ORIGINAL ? "original" : "enhanced");
    r |= ico_config_set_string("video.resolution", ico_video_resolution_name(&o, res, sizeof(res)));
    r |= ico_config_set_string("video.aspect", ico_video_aspect_name(o.aspect));
    r |= ico_config_set_string("video.window_mode", ico_video_window_mode_name(o.windowMode));
    r |= ico_config_set_bool("video.fullscreen", o.windowMode == ICO_WINDOW_FULLSCREEN);
    r |= ico_config_set_bool("video.vsync", o.vsync);
    r |= ico_config_set_string("video.texture_filter", ico_video_filter_name(o.filter));
    r |= ico_config_set_bool("video.full_height", o.fullHeight);
    r |= ico_config_set_bool("video.full_pixel", o.fullPixel);
    r |= ico_config_set_string("video.anti_aliasing", ico_video_anti_alias_name(o.antiAlias));
    r |= ico_config_set_string("video.framerate",
                               ico_video_framerate_name(o.framerate, fr, sizeof(fr)));
    r |= ico_config_set_bool("video.crt", o.crt);
    r |= ico_config_set_string("video.crt_mode", ico_video_crt_mode_name(o.crtMode));
    /* to the hundredth, without float noise (the Settings row steps tenths;
       a hand-set 0.25 is kept) */
    r |= ico_config_set_float("video.crt_strength",
                              (double)(int)(o.crtStrength * 100.0f + 0.5f) / 100.0);
    /* the colour adjustment always: each has a row in the menu */
    r |= ico_config_set_int("video.gamma", o.toneGamma);
    r |= ico_config_set_int("video.brightness", o.toneBrightness);
    r |= ico_config_set_int("video.contrast", o.toneContrast);
    r |= ico_config_set_int("video.saturation", o.toneSaturation);
    /* the overrides only when set: an absent key is the mode's value */
    {
        static const char *const keys[5] = {"video.crt_scanlines", "video.crt_mask",
                                            "video.crt_halation", "video.crt_bloom",
                                            "video.crt_curvature"};
        const float v[5] = {o.crtScanlines, o.crtMask, o.crtHalation, o.crtBloom, o.crtCurvature};
        for (int i = 0; i < 5; i++) {
            if (v[i] >= 0.0f) {
                r |= ico_config_set_float(keys[i], (double)v[i]);
            }
        }
    }
    r |= ico_config_set_bool("video.texture_pack", o.texturePack);
    r |= ico_config_set_bool("video.dump_textures", o.dumpTextures);
    r |= ico_config_set_bool("video.model_pack", o.modelPack);
    r |= ico_config_set_bool("video.dump_models", o.dumpModels);
    r |= ico_config_set_bool("video.show_fps", o.showFps);
    r |= ico_config_set_string("video.downsample", ico_video_downsample_name(o.downsample));
    r |= ico_config_set_string("video.upscaling", ico_video_upscale_name(o.upscale));
    r |= ico_config_set_int("video.upscaling_sharpness", o.upscaleSharpness);
    r |= ico_config_set_string("video.upscaling_quality",
                               ico_video_upscale_quality_name(o.upscaleQuality));
    /* the config-only keys only when not at their defaults, as the CRT
       overrides: an absent key is the default */
    if (o.texturePackBudgetMb != ICO_TEXPACK_BUDGET_DEFAULT) {
        r |= ico_config_set_int("video.texture_pack_budget_mb", o.texturePackBudgetMb);
    }
    if (!o.texturePackPrecache) {
        r |= ico_config_set_bool("video.texture_pack_precache", 0);
    }
    if (o.texturePackCacheMb != 0) {
        r |= ico_config_set_int("video.texture_pack_cache_mb", o.texturePackCacheMb);
    }
    /* the effects always: each has a row in the menu, as texture_pack */
    r |= ico_config_set_bool("video.effect_glow", o.effectGlow);
    r |= ico_config_set_bool("video.effect_depth_of_field", o.effectDepthOfField);
    r |= ico_config_set_bool("video.effect_softening", o.effectSoftening);
    r |= ico_config_set_bool("video.effect_motion_blur", o.effectMotionBlur);
    r |= ico_config_set_string("video.effect_motion_blur_mode",
                               o.effectMotionBlurSmooth ? "smooth" : "original");
    r |= ico_config_set_int("video.effect_motion_blur_strength", o.effectMotionBlurStrength);
    r |=
        ico_config_set_string("video.effect_glow_mode", o.effectGlowSmooth ? "smooth" : "original");
    r |= ico_config_set_bool("video.effect_fog", o.effectFog);
    r |= ico_config_set_bool("video.effect_cinematic_bars", o.effectCinematicBars);
    /* file-only, so only when not at its default, or to keep a key the
       file already has in step (2: no key) */
    if (!o.effectsDepth || ico_config_get_bool("video.effects_depth", 2) != 2) {
        r |= ico_config_set_bool("video.effects_depth", o.effectsDepth);
    }
    return r != 0 ? -1 : ico_config_save();
}

void ico_video_reload(void)
{
    s_read = 0;
    s_settle.pending = s_settle.windowMode = 0;
    s_settle.choices = 0;
}

void ico_video_set_window(int w, int h)
{
    s_winW = w > 0 ? w : 0;
    s_winH = h > 0 ? h : 0;
}

float ico_video_aspect(void)
{
    IcoVideoOptions o;
    float a;

    ico_video_in_force(&o);
    switch (o.aspect) {
    case ICO_ASPECT_16_10:
        return 16.0f / 10.0f;
    case ICO_ASPECT_16_9:
        return ASPECT_16_9;
    case ICO_ASPECT_21_9:
        return ASPECT_21_9;
    case ICO_ASPECT_32_9:
        return ASPECT_32_9;
    case ICO_ASPECT_48_9:
        return ASPECT_48_9;
    case ICO_ASPECT_AUTO:
        if (s_winW <= 0 || s_winH <= 0) {
            return ASPECT_4_3;
        }
        a = (float)s_winW / (float)s_winH;
        return a < ASPECT_4_3 ? ASPECT_4_3 : (a > ICO_ASPECT_MAX ? ICO_ASPECT_MAX : a);
    default:
        return ASPECT_4_3;
    }
}

static float s_forceAspect; /* ico_video_frame_force_aspect, 0: none */

void ico_video_frame_force_aspect(float aspect)
{
    s_forceAspect = aspect > 0.0f ? aspect : 0.0f;
}

int ico_video_frame_forced(void)
{
    return s_forceAspect > 0.0f;
}

void ico_video_frame(IcoFrame *out, int h)
{
    ico_frame_make(out, s_forceAspect > 0.0f ? s_forceAspect : ico_video_aspect(), h);
}

/* the effect switches, read once a frame at most by the game */
int ico_video_effect_glow(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.effectGlow;
}

int ico_video_effect_depth_of_field(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.effectDepthOfField;
}

int ico_video_effect_softening(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.effectSoftening;
}

int ico_video_effect_motion_blur(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.effectMotionBlur;
}

int ico_video_effect_motion_blur_smooth(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.effectMotionBlur && s_live.effectMotionBlurSmooth;
}

int ico_video_effect_motion_blur_strength(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.effectMotionBlurStrength;
}

int ico_video_motion_blur_strength_clamp(int v)
{
    if (v <= ICO_MOTION_BLUR_STRENGTH_MIN) {
        return ICO_MOTION_BLUR_STRENGTH_MIN;
    }
    if (v >= ICO_MOTION_BLUR_STRENGTH_MAX) {
        return ICO_MOTION_BLUR_STRENGTH_MAX;
    }
    return (v + ICO_MOTION_BLUR_STRENGTH_STEP / 2) / ICO_MOTION_BLUR_STRENGTH_STEP *
           ICO_MOTION_BLUR_STRENGTH_STEP;
}

int ico_video_tone_clamp(int v)
{
    return v < ICO_TONE_MIN ? ICO_TONE_MIN : v > ICO_TONE_MAX ? ICO_TONE_MAX : v;
}

int ico_video_effect_glow_smooth(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.effectGlow && s_live.effectGlowSmooth;
}

const char *ico_video_glow_name(const IcoVideoOptions *o)
{
    return !o->effectGlow ? "off" : o->effectGlowSmooth ? "smooth" : "original";
}

const char *ico_video_motion_blur_name(const IcoVideoOptions *o)
{
    return !o->effectMotionBlur ? "off" : o->effectMotionBlurSmooth ? "smooth" : "original";
}

int ico_video_parse_motion_blur_mode(const char *s, int *smooth)
{
    if (s != NULL && lower_eq(s, "original")) {
        *smooth = 0;
        return 0;
    }
    if (s != NULL && lower_eq(s, "smooth")) {
        *smooth = 1;
        return 0;
    }
    return -1;
}

int ico_video_effect_fog(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.effectFog;
}

int ico_video_effect_cinematic_bars(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.effectCinematicBars;
}

int ico_video_effects_depth(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.effectsDepth;
}

int ico_video_original(void)
{
    if (!s_read) {
        read_config();
    }
    return ico_video_preset_rows(&s_live) == ICO_VIDEO_ORIGINAL;
}

int ico_video_anti_alias(void)
{
    if (!s_read) {
        read_config();
    }
    return ico_video_preset_rows(&s_live) == ICO_VIDEO_ORIGINAL ? ICO_AA_OFF : s_live.antiAlias;
}

void ico_video_set_anti_alias(int aa)
{
    IcoVideoOptions o;

    ico_video_get(&o);
    o.antiAlias = aa;
    ico_video_set(&o);
}

int ico_video_model_pack(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.modelPack;
}

int ico_video_dump_models(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.dumpModels;
}

int ico_video_show_fps(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.showFps;
}

int ico_video_downsample(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.downsample;
}

int ico_video_upscale(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.upscale;
}

int ico_video_upscale_quality(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.upscaleQuality;
}

int ico_video_upscale_sharpness(void)
{
    if (!s_read) {
        read_config();
    }
    return s_live.upscaleSharpness;
}

int ico_video_framerate(void)
{
    IcoVideoOptions o;

    ico_video_in_force(&o);
    /* whatever the preset: the Original picture is the PS2's per tick,
       and "uncapped" presents it between ticks too */
    return o.framerate;
}

int ico_video_interpolate(void)
{
    /* the window's rule (window_host.c: rs->interpolate) */
    return ico_video_framerate() != ICO_FRAMERATE_ORIGINAL;
}

/* the camera-cut signal (video_options.h) */
static unsigned s_cutSerial;

void ico_video_camera_cut(void)
{
    s_cutSerial++;
}

unsigned ico_video_cut_serial(void)
{
    return s_cutSerial;
}

/* ico_video_changes_text's preset word, as the window's lines write it */
static const char *preset_label(const IcoVideoOptions *o)
{
    const int p = ico_video_preset(o);

    return p == ICO_VIDEO_ORIGINAL ? "Original" : (p == ICO_VIDEO_ENHANCED ? "Enhanced" : "Custom");
}

/* one field: ", name old -> new" when old and new differ */
static void changes_field(char *out, unsigned size, const char *name, const char *was,
                          const char *now)
{
    const size_t len = strlen(out);

    if (strcmp(was, now) != 0 && len < size) {
        snprintf(out + len, size - len, "%s%s %s -> %s", len ? ", " : "", name, was, now);
    }
}

int ico_video_changes_text(const IcoVideoOptions *was, const IcoVideoOptions *now, char *out,
                           unsigned size)
{
    const IcoVideoOptions *p = was, *o = now;
    char a[32], b[32];

    if (size == 0) {
        return 0;
    }
    out[0] = '\0';
    changes_field(out, size, "preset", preset_label(p), preset_label(o));
    changes_field(out, size, "resolution", ico_video_resolution_name(p, a, sizeof(a)),
                  ico_video_resolution_name(o, b, sizeof(b)));
    changes_field(out, size, "aspect", ico_video_aspect_name(p->aspect),
                  ico_video_aspect_name(o->aspect));
    changes_field(out, size, "window mode", ico_video_window_mode_name(p->windowMode),
                  ico_video_window_mode_name(o->windowMode));
    changes_field(out, size, "vsync", p->vsync ? "on" : "off", o->vsync ? "on" : "off");
    changes_field(out, size, "texture filter", ico_video_filter_name(p->filter),
                  ico_video_filter_name(o->filter));
    changes_field(out, size, "height", p->fullHeight ? "full" : "half",
                  o->fullHeight ? "full" : "half");
    changes_field(out, size, "framerate", ico_video_framerate_name(p->framerate, a, sizeof(a)),
                  ico_video_framerate_name(o->framerate, b, sizeof(b)));
    changes_field(out, size, "crt", p->crt ? ico_video_crt_mode_name(p->crtMode) : "off",
                  o->crt ? ico_video_crt_mode_name(o->crtMode) : "off");
    snprintf(a, sizeof(a), "%.2f", (double)p->crtStrength);
    snprintf(b, sizeof(b), "%.2f", (double)o->crtStrength);
    changes_field(out, size, "crt strength", a, b);
    snprintf(a, sizeof(a), "%d", p->toneGamma);
    snprintf(b, sizeof(b), "%d", o->toneGamma);
    changes_field(out, size, "gamma", a, b);
    snprintf(a, sizeof(a), "%d", p->toneBrightness);
    snprintf(b, sizeof(b), "%d", o->toneBrightness);
    changes_field(out, size, "brightness", a, b);
    snprintf(a, sizeof(a), "%d", p->toneContrast);
    snprintf(b, sizeof(b), "%d", o->toneContrast);
    changes_field(out, size, "contrast", a, b);
    snprintf(a, sizeof(a), "%d", p->toneSaturation);
    snprintf(b, sizeof(b), "%d", o->toneSaturation);
    changes_field(out, size, "saturation", a, b);
    changes_field(out, size, "texture pack", p->texturePack ? "on" : "off",
                  o->texturePack ? "on" : "off");
    changes_field(out, size, "dump textures", p->dumpTextures ? "on" : "off",
                  o->dumpTextures ? "on" : "off");
    changes_field(out, size, "model pack", p->modelPack ? "on" : "off",
                  o->modelPack ? "on" : "off");
    changes_field(out, size, "dump models", p->dumpModels ? "on" : "off",
                  o->dumpModels ? "on" : "off");
    changes_field(out, size, "motion blur", ico_video_motion_blur_name(p),
                  ico_video_motion_blur_name(o));
    snprintf(a, sizeof(a), "%d %%", p->effectMotionBlurStrength);
    snprintf(b, sizeof(b), "%d %%", o->effectMotionBlurStrength);
    changes_field(out, size, "motion blur strength", a, b);
    changes_field(out, size, "glow", ico_video_glow_name(p), ico_video_glow_name(o));
    return (int)strlen(out);
}
