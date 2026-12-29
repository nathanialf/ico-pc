/* rd_mblur_pass.c: the motion blur drawn inside SCENE's open pass by a
 * constant-factor fixed-function blend (rd_mblur_pass.h). */
#include "rd_mblur_pass.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_device_rows.h"
#include "rd_mblur_spec.h" /* rd__mblur_spec_general_key: the motion blur's key */
#include "rd_replay.h"

static const char *const kWhy[RD_MP_WHY_COUNT] = {
    [RD_MP_WHY_DRAWN] = "drawn by the constant blend",
    [RD_MP_WHY_OFF] = "off",
    [RD_MP_WHY_TEST] = "its self-test has not passed",
    [RD_MP_WHY_FIX] = "FIX above 64",
    [RD_MP_WHY_STATE] = "not the motion blur's state (LERP FIX, no PABE, DATE or alpha test)",
    [RD_MP_WHY_PATH] = "the exact blend, GS state as shader data, the MSAA epoch or no module",
    [RD_MP_WHY_PIPE] = "its pipeline not made",
};

const char *rd__mblur_pass_why_text(int why)
{
    return why >= 0 && why < RD_MP_WHY_COUNT ? kWhy[why] : "?";
}

/* ------------------------------------------------------------ the arithmetic */

int rd__mblur_pass_state_why(const RdDrawState *d, int textured)
{
    if (!textured || !d->abe || d->blend >= RD_BLEND_COUNT ||
        rd__alpha_register(d->blend) != 0x64u /* A Cs, B Cd, C FIX, D Cd */ || d->pabe ||
        d->test.date != RD_DATE_OFF || d->test.ate) {
        return RD_MP_WHY_STATE;
    }
    if (d->blendFix == 0 || d->blendFix > RD_MP_FIX_MAX) {
        return RD_MP_WHY_FIX;
    }
    return RD_MP_WHY_DRAWN;
}

int rd__mblur_pass_gs(int cs, int cd, int fix)
{
    const int p = (cs - cd) * fix;
    const int q = p >= 0 ? p / 128 : -((-p + 127) / 128); /* p >> 7, arithmetic */
    return q + cd;
}

/* x to m significant bits, to the nearest (0: x itself) */
static double sig(double x, int m)
{
    if (m <= 0 || x == 0.0) {
        return x;
    }
    int e;
    (void)frexp(x, &e);
    const double u = ldexp(1.0, e - m);
    return floor(x / u + 0.5) * u;
}

int rd__mblur_pass_hw(int cs, int cd, int fix, int kbits, int mbits, int perTerm)
{
    const int f = fix < 0 ? 0 : (fix > 128 ? 128 : fix);
    /* fx_frame_ps's premultiplied source term (FXF_OUT_PREMUL), the GS's
       own floor: an exact level, which the blender takes as it is */
    const int src = (cs * f) >> 7;
    double k = (double)f / 128.0;
    if (kbits > 0) {
        const double m = (double)((1u << kbits) - 1u);
        k = floor(k * m + 0.5) / m;
    }
    if (perTerm) {
        /* an 8-bit blender rounding each product (lavapipe) */
        const int v = src + (int)floor((double)cd * (1.0 - k) + 0.5);
        return v < 0 ? 0 : (v > 255 ? 255 : v);
    }
    const double b = (double)cd / 255.0;
    const double s =
        sig(sig((double)src / 255.0, mbits) + sig(b * sig(1.0 - k, mbits), mbits), mbits);
    const int v = (int)floor(s * 255.0 + 0.5);
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

uint32_t rd__mblur_pass_drift_bound(int fix)
{
    if (fix <= 0 || fix >= 128) {
        return 0;
    }
    return (uint32_t)((128 + (128 - fix) - 1) / (128 - fix));
}

/* ------------------------------------------------------------ the mode */

static struct {
    int env;    /* -2 not read */
    int asked;  /* -1 not read */
    int force;  /* -1 none */
    int test;   /* -1 not run, 0 failed, 1 passed, 2 not applicable */
    bool lost;  /* a start after a lost one (ICO_LOSS_ROW), read with asked */
    bool basic; /* SCENE within the gate (the bench's row), whatever the shown picture */
    char words[240];
    bool inSelftest, selfOn, sabotageNow;
    bool said[RD_MP_WHY_COUNT];
    uint32_t rReplay, rDrawn, rKept;
    int rWhy;
    uint64_t drawn, kept;
} s_mp = {.env = -2, .asked = -1, .force = -1, .test = -1};

static struct {
    uint64_t drawn;
    uint64_t why[RD_MP_WHY_COUNT];
    uint32_t w, h;
} s_blk;

int rd__mblur_pass_env(void)
{
    if (s_mp.env == -2) {
        const char *e = getenv("ICO_RD_MBLUR_PASS"); /* the tests' word: no config key */
        s_mp.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "sabotage") == 0                   ? 2
                   : strcmp(e, "bench") == 0                      ? 3
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_mp.env < 0) {
            rd__log("mblur pass: ICO_RD_MBLUR_PASS=%s is none of 0, 1, sabotage, bench: unset", e);
        }
    }
    return s_mp.env;
}

bool rd__mblur_pass_asked(void)
{
    if (s_mp.asked < 0) {
        const int e = rd__mblur_pass_env();
        const bool row = e < 0 && rd__device_value(RHI_DC_MBLUR_PASS) != 0;
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_mp.lost = lost;
        s_mp.asked = (e >= 1 || row) && !lost ? 1 : 0;
        const bool bench = !s_mp.asked && e < 0 && !lost && RD_MBLUR_PASS_BENCH;
        rd__log(
            "mblur pass: %s (%s): the motion blur drawn inside SCENE's open pass by the "
            "fixed-function blend (Cs FIX >> 7) + Cd (1 - k), k = FIX / 128, where the pass cannot read "
            "its own colour, held to the gate (%u level a picture, %u levels steady, FIX up "
            "to %u); the gate does not hold on the shown picture: later effects take its "
            "one-sided level up to 3 on the host A/B, so no device-table row may turn it on, and "
            "its self-test refuses it there",
            s_mp.asked ? "asked, held until its start-up self-test passes"
            : bench    ? "off (its self-test still run for the bench's priced row)"
                       : "off",
            e == 0   ? "ICO_RD_MBLUR_PASS=0"
            : e == 1 ? "ICO_RD_MBLUR_PASS=1"
            : e == 2 ? "ICO_RD_MBLUR_PASS=sabotage"
            : e == 3 ? "ICO_RD_MBLUR_PASS=bench"
            : lost   ? "the loss ladder: a start after a lost one"
            : row    ? "the device table's MBLUR_PASS"
                     : "the build's default: it priced slower than the swap on the Adreno 640",
            RD_MP_GATE_LEVELS, RD_MP_DRIFT_LEVELS, RD_MP_FIX_MAX);
    }
    return s_mp.asked != 0;
}

/* the self-test runs where the path is asked, and in a release candidate
 * where nothing turned it off, so the bench can draw it the other way */
static bool mpTestWanted(void)
{
    return rd__mblur_pass_asked() ||
           (RD_MBLUR_PASS_BENCH && rd__mblur_pass_env() < 0 && !s_mp.lost);
}

bool rd__mblur_pass_ready(int test, bool basic, bool bench)
{
    return test == 1 || (bench && basic && test == 0);
}

bool rd__mblur_pass_bench_ok(void)
{
    return s_mp.test == 1 || (s_mp.test == 0 && s_mp.basic);
}

int rd__mblur_pass_shown(int level)
{
    const int v = (level * (int)RD_MP_SHOWN_TINT) >> 7;
    return v > 255 ? 255 : v;
}

bool rd__mblur_pass_on(void)
{
    if (s_mp.inSelftest) {
        return s_mp.selfOn;
    }
    if (s_mp.force >= 0) {
        return s_mp.force == 1 && rd__mblur_pass_ready(s_mp.test, s_mp.basic, true);
    }
    return rd__mblur_pass_asked() &&
           rd__mblur_pass_ready(s_mp.test, s_mp.basic, rd__mblur_pass_env() == 3);
}

void rd__mblur_pass_force(int v)
{
    s_mp.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__mblur_pass_test_state(const char **words)
{
    if (words) {
        *words = s_mp.words[0] ? s_mp.words : "not run";
    }
    return s_mp.test;
}

/* ------------------------------------------------------------ the draw */

int rd__mblur_pass_why(const RdFxDraw *x)
{
    if (x->c->b[0] != RD_POST_MOTION_BLUR) {
        return -1; /* not the motion blur: not counted */
    }
    if (!s_mp.inSelftest && !rd__mblur_pass_asked() && s_mp.force != 1) {
        return RD_MP_WHY_OFF; /* not asked, and not the bench's variant */
    }
    if (!rd__mblur_pass_on()) {
        return s_mp.inSelftest || s_mp.force == 0 ? RD_MP_WHY_OFF : RD_MP_WHY_TEST;
    }
    const int st = rd__mblur_pass_state_why(x->d, x->textured);
    if (st != RD_MP_WHY_DRAWN) {
        return st;
    }
    if (g_rd.dstMode != RD_BLEND_EXACT_OFF || rd__replay_msaa_want() > 1u || rd__uber_on() ||
        !g_rd.fs[RD_FS_FX_FRAME].id || x->tc->format != RHI_FMT_RGBA8_UNORM) {
        return RD_MP_WHY_PATH;
    }
    return RD_MP_WHY_DRAWN;
}

void rd__mblur_pass_key_of(RdPipeKeyInt *k)
{
    k->fs = RD_FS_FX_FRAME;
    k->gs.blend = RD_BLEND_LERP_FIX;
    k->gs.nodual = (uint8_t)RD_NODUAL_CONSTLERP;
}

uint32_t rd__mblur_pass_flags(void)
{
    /* the sabotage: Cs not premultiplied, so added whole over Cd (1 - k) */
    return s_mp.sabotageNow ? 0u : (uint32_t)RD_FXF_OUT_PREMUL;
}

void rd__mblur_pass_bind(RhiCommandList cl, uint32_t fix)
{
    const float k = fix >= 128u ? 1.0f : (float)fix / 128.0f; /* exact in a float */
    const float c[4] = {k, k, k, k};
    rhi_cmd_set_blend_constant(cl, c);
}

uint32_t rd__mblur_pass_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (!mpTestWanted() || !g_rd.fs[RD_FS_FX_FRAME].id || rd__uber_on()) {
        return n;
    }
    RdPipeKeyInt k = rd__mblur_spec_general_key();
    rd__mblur_pass_key_of(&k);
    return rd__add_pipe_key(out, max, n, &k);
}

void rd__mblur_pass_note(int why, uint32_t w, uint32_t h)
{
    if (why < 0 || why >= RD_MP_WHY_COUNT) {
        return;
    }
    if (s_mp.rReplay != g_rd.replayCounter) {
        s_mp.rReplay = g_rd.replayCounter;
        s_mp.rDrawn = s_mp.rKept = 0;
        s_mp.rWhy = RD_MP_WHY_DRAWN;
    }
    if (why == RD_MP_WHY_DRAWN) {
        s_mp.rDrawn++;
    } else {
        s_mp.rKept++;
        s_mp.rWhy = why;
    }
    if (s_mp.inSelftest) {
        return; /* the self-test's replays: this replay's counts alone */
    }
    if (why == RD_MP_WHY_DRAWN) {
        s_mp.drawn++;
        __atomic_add_fetch(&s_blk.drawn, 1, __ATOMIC_RELAXED);
    } else {
        s_mp.kept++;
        __atomic_add_fetch(&s_blk.why[why], 1, __ATOMIC_RELAXED);
    }
    __atomic_store_n(&s_blk.w, w, __ATOMIC_RELAXED);
    __atomic_store_n(&s_blk.h, h, __ATOMIC_RELAXED);
    if (s_mp.said[why]) {
        return;
    }
    s_mp.said[why] = true;
    if (why == RD_MP_WHY_DRAWN) {
        rd__log("mblur pass: the motion blur drawn by the constant blend in place of its swap "
                "(%ux%u; in SCENE's open pass only where that pass binds no depth: its key has "
                "none, so a pass with SCENE's depth is ended for it and the passes are the "
                "swap's; reported once)",
                w, h);
    } else if (why != RD_MP_WHY_OFF) {
        rd__log("mblur pass: a motion blur keeps its swap: %s (reported once for each reason)",
                kWhy[why]);
    }
}

void rd__mblur_pass_replay(uint32_t *drawn, uint32_t *kept, int *why)
{
    const bool now = s_mp.rReplay == g_rd.replayCounter;
    *drawn = now ? s_mp.rDrawn : 0u;
    *kept = now ? s_mp.rKept : 0u;
    *why = now ? s_mp.rWhy : RD_MP_WHY_DRAWN;
}

void rd__mblur_pass_counts(uint64_t *drawn, uint64_t *kept)
{
    *drawn = s_mp.drawn;
    *kept = s_mp.kept;
}

int rd__mblur_pass_line_text(char *buf, size_t n, uint64_t drawn,
                             const uint64_t why[RD_MP_WHY_COUNT], uint32_t w, uint32_t h)
{
    char whyText[512] = "";
    size_t at = 0;
    uint64_t kept = 0;
    for (int i = 1; i < RD_MP_WHY_COUNT; i++) {
        kept += why[i];
        if (!why[i]) {
            continue;
        }
        const int m = snprintf(whyText + at, sizeof(whyText) - at, "%s%llu %s", at ? ", " : " (",
                               (unsigned long long)why[i], kWhy[i]);
        if (m < 0 || (size_t)m >= sizeof(whyText) - at) {
            break;
        }
        at += (size_t)m;
    }
    /* no passes claimed: the draw begins a pass of its own where SCENE's
     * open pass binds its depth (rd_mblur_pass.h), every committed frame */
    return snprintf(buf, n,
                    "window: mblur pass: %llu motion blurs drawn by the constant blend in place of "
                    "the swap, %llu kept the swap%s%s (%ux%u)",
                    (unsigned long long)drawn, (unsigned long long)kept, whyText, at ? ")" : "", w,
                    h);
}

void rd__mblur_pass_line(void)
{
    const uint64_t drawn = __atomic_exchange_n(&s_blk.drawn, 0, __ATOMIC_RELAXED);
    uint64_t why[RD_MP_WHY_COUNT];
    uint64_t kept = 0;
    for (int i = 0; i < RD_MP_WHY_COUNT; i++) {
        why[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
        kept += i ? why[i] : 0u;
    }
    if (drawn + kept == 0 || (drawn == 0 && why[RD_MP_WHY_OFF] == kept)) {
        return; /* no motion blur, or the path off: nothing to say */
    }
    char line[1024];
    (void)rd__mblur_pass_line_text(line, sizeof(line), drawn, why,
                                   __atomic_load_n(&s_blk.w, __ATOMIC_RELAXED),
                                   __atomic_load_n(&s_blk.h, __ATOMIC_RELAXED));
    fprintf(stderr, "%s\n", line);
}

/* ------------------------------------------------------------ the self-test
 * A frame of its own: list 0 draws an 8 x 8 grid of bright cells into
 * DISPLAY (no depth) and an 8 x 8 grid of dark cells into SCENE (cleared,
 * its depth too); list 7 is MotionBlur's sprite (staticBlur.c: DISPLAY's
 * RGB24 view, bilinear, LERP FIX 36, Z ALWAYS, no Z write) over SCENE.
 * Replayed with the path off (the swap) and on, MSAA held off; SCENE read
 * at a 16 x 16 grid of texels.  It passes when the replay with the path on
 * drew the motion blur by the blend, the one with it off did not, and
 * every channel of every texel is within RD_MP_GATE_LEVELS, on SCENE and
 * on the shown picture after a later effect: each texel both ways through
 * the reduction's tint at RD_MP_SHOWN_TINT (the GS's MODULATE, (C x T) >>
 * 7, the largest the A/B's fixtures carry) must stay within the gate too.
 * The form's error is one-sided where the source is above the destination
 * (the cells' case), so a later gain above 1 turns some +1 into +2: the
 * A/B's picture measured up to +3 after the glow, the aura, the softening
 * and the reduction, and the self-test now refuses where the A/B does
 * (SCENE within the gate alone is kept for the bench's priced row).  The
 * cells' contrast (Cs at least 200 a channel) makes the sabotage (Cs not
 * premultiplied: Cs + Cd (1 - k)) at least 140 levels off. */

#define MP_CELLS 8
#define MP_GRID 16
#define MP_SAMPLES (MP_GRID * MP_GRID)
#define MP_FIX 36u

static bool mpSprite(RdFrame *f, int list, int32_t ox, int32_t oy, int32_t x0, int32_t y0,
                     int32_t x1, int32_t y1, const uint8_t rgba[4])
{
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    for (int k = 0; k < 2; k++) {
        v[k].x = (ox + (k ? x1 : x0)) * 16;
        v[k].y = (oy + (k ? y1 : y0)) * 16;
        v[k].q = 1.0f;
        memcpy(v[k].rgba, rgba, 4);
    }
    RdCmd *c = rd__st_push(f, list, RDC_SCREEN);
    if (c) {
        c->b[0] = RD_PRIM_SPRITES;
        c->b[1] = RD_SPACE_FULLFRAME;
        c->u[0] = rd__frame_payload(f, v, (uint32_t)sizeof(v));
        c->u[1] = 2;
    }
    return c != NULL;
}

static bool mpFlat(RdFrame *f, int list)
{
    return rd__st_push(f, list, RDC_TEXTURE_OFF) && rd__st_push1(f, list, RDC_ABE, 0) &&
           rd__st_test(f, list, RD_TEST_Z_ALWAYS) &&
           rd__st_push1(f, list, RDC_ZWRITE, RD_ZWRITE_OFF) && rd__st_push1(f, list, RDC_FBA, 0) &&
           rd__st_push1(f, list, RDC_SHADE, 0);
}

static bool mpCells(RdFrame *f, uint32_t w, uint32_t h, int bright)
{
    const int32_t ox = 2048 - (int32_t)(w / 2), oy = 2048 - (int32_t)(h / 2);
    bool ok = true;
    for (int cell = 0; ok && cell < MP_CELLS * MP_CELLS; cell++) {
        const int cx = cell % MP_CELLS, cy = cell / MP_CELLS;
        uint8_t rgba[4] = {(uint8_t)((cell * 3) % 40), (uint8_t)((cell * 5) % 30),
                           (uint8_t)((cell * 11) % 45), 0x40};
        if (bright) {
            rgba[0] = (uint8_t)(200 + (cell * 7) % 56);
            rgba[1] = (uint8_t)(255 - (cell * 5) % 50);
            rgba[2] = (uint8_t)(210 + (cell * 3) % 46);
            rgba[3] = 0x80;
        }
        ok = mpSprite(f, 0, ox, oy, (int32_t)((uint32_t)cx * w / MP_CELLS),
                      (int32_t)((uint32_t)cy * h / MP_CELLS),
                      (int32_t)((uint32_t)(cx + 1) * w / MP_CELLS),
                      (int32_t)((uint32_t)(cy + 1) * h / MP_CELLS), rgba);
    }
    return ok;
}

static bool mpBuildFrame(RdFrame *f, uint32_t scene, uint32_t display, uint32_t w, uint32_t h,
                         uint32_t dw, uint32_t dh)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->gsW = w;
    f->gsH = h;
    /* list 0: DISPLAY's cells (no depth), then SCENE cleared and its cells */
    RdCmd *c = rd__st_push(f, 0, RDC_TARGET);
    if (c) {
        c->u[0] = display;
        c->u[1] = 0;
        c->u[2] = (dw & 0xFFFF) | ((dh & 0xFFFF) << 16);
        c->b[0] = RD_TARGET_OFFSET;
    }
    bool ok = c && mpFlat(f, 0) && mpCells(f, dw, dh, 1) && rd__st_target(f, 0, scene, w, h);
    c = rd__st_push(f, 0, RDC_CLEAR);
    if (c) {
        c->u[0] = scene;
        c->b[0] = 0x08;
        c->b[1] = 0x10;
        c->b[2] = 0x18;
        c->b[3] = 0x40;
        c->b[4] = 1; /* the depth too */
        c->u[1] = 0;
    }
    ok = ok && c && mpFlat(f, 0) && mpCells(f, w, h, 0);
    /* list 7: MotionBlur's state and sprite */
    const RdTex view = rd_target_texture((RdTarget){display}, RD_VIEW_RGB24_TA0);
    ok = ok && view.id && rd__st_target(f, 7, scene, w, h) && mpFlat(f, 7) &&
         rd__st_push1(f, 7, RDC_PABE, 0);
    c = rd__st_push(f, 7, RDC_ALPHA);
    if (c) {
        c->b[0] = RD_BLEND_LERP_FIX;
        c->b[1] = (uint8_t)MP_FIX;
    }
    ok = ok && c;
    c = rd__st_push(f, 7, RDC_TEXTURE);
    if (c) {
        c->u[0] = view.id;
        c->b[0] = RD_TEXFN_MODULATE;
        c->b[1] = RD_TCC_RGBA;
    }
    ok = ok && c;
    c = rd__st_push(f, 7, RDC_FILTER);
    if (c) {
        c->b[0] = RD_FILTER_LINEAR;
        c->b[1] = RD_FILTER_LINEAR;
    }
    ok = ok && c && rd__st_push1(f, 7, RDC_ABE, 1);
    RdPostRec p;
    memset(&p, 0, sizeof(p));
    p.src = display;
    p.dst = scene;
    p.srcView = RD_VIEW_RGB24_TA0;
    p.rgba[0] = p.rgba[1] = p.rgba[2] = p.rgba[3] = 0x80;
    p.fix = (uint8_t)MP_FIX;
    p.blend = RD_BLEND_LERP_FIX;
    p.abe = 1;
    p.exactInt = 1;
    /* MotionBlur's rect and UVs: the frame's corners less 1/4 pixel,
     * DISPLAY's rows stretched over SCENE's */
    p.rect[0] = (float)(0x8000 - (int32_t)w * 8 - 4);
    p.rect[1] = (float)(0x8000 - (int32_t)h * 8 - 4);
    p.rect[2] = p.rect[0] + (float)(w * 16);
    p.rect[3] = p.rect[1] + (float)(h * 16);
    p.uv[0] = 4.0f;
    p.uv[1] = 4.0f;
    p.uv[2] = (float)(4 + dw * 16);
    p.uv[3] = (float)(4 + dh * 16);
    p.scalar[0] = 1024.0f;
    p.scalar[1] = 1024.0f;
    p.scalar[2] = 1.0f;
    p.lutOffset = ~0u;
    c = rd__st_push(f, 7, RDC_POST_STUB);
    if (c) {
        c->b[0] = RD_POST_MOTION_BLUR;
        c->u[1] = rd__frame_payload(f, &p, (uint32_t)sizeof(p));
        c->u[2] = (uint32_t)sizeof(p);
    }
    return ok && c;
}

bool rd__mblur_pass_build_frame(RdFrame *f, uint32_t scene, uint32_t display, uint32_t w,
                                uint32_t h, uint32_t dw, uint32_t dh)
{
    return mpBuildFrame(f, scene, display, w, h, dw, dh);
}

static struct {
    RhiTexture tex;
    RhiState state;
} s_mpRead;

/* one replay of f with the path on or off, SCENE read at the grid */
static bool mpRun(const RdFrame *f, RdTargetRec *t, bool on, uint8_t px[MP_SAMPLES * 4],
                  uint32_t *drawn)
{
    s_mp.inSelftest = true;
    s_mp.selfOn = on;
    s_mp.sabotageNow = on && rd__mblur_pass_env() == 2;
    const bool ok = rd__replay_frame(f, 0, false);
    uint32_t kept = 0;
    int why = RD_MP_WHY_DRAWN;
    rd__mblur_pass_replay(drawn, &kept, &why);
    s_mp.inSelftest = false;
    s_mp.selfOn = false;
    s_mp.sabotageNow = false;
    if (!ok) {
        return false;
    }
    if (!s_mpRead.tex.id) {
        s_mpRead.tex = rhi_create_texture(&(RhiTextureDesc){MP_SAMPLES, 1, 1, t->format,
                                                            RHI_TEX_COPY_DST | RHI_TEX_COPY_SRC,
                                                            "rd mblur pass self-test", 0});
        s_mpRead.state = RHI_STATE_UNDEFINED;
        if (!s_mpRead.tex.id) {
            return false;
        }
    }
    RhiCommandList cl = rhi_begin_commands();
    if (!cl.id) {
        return false;
    }
    rd__transition(cl, t->color, &t->colorState, RHI_STATE_COPY_SRC);
    rd__transition(cl, s_mpRead.tex, &s_mpRead.state, RHI_STATE_COPY_DST);
    for (uint32_t k = 0; k < MP_SAMPLES; k++) {
        const uint32_t gx = k % MP_GRID, gy = k / MP_GRID;
        const uint32_t x = (2u * gx + 1u) * t->tw / (2u * MP_GRID);
        const uint32_t y = (2u * gy + 1u) * t->th / (2u * MP_GRID);
        rhi_cmd_copy_texture(cl, t->color, (RhiRect){(int32_t)x, (int32_t)y, 1, 1}, s_mpRead.tex,
                             (int32_t)k, 0);
    }
    rhi_end_commands(cl);
    rhi_submit(cl);
    return rd__read_rhi_texture(s_mpRead.tex, &s_mpRead.state, MP_SAMPLES, 1, px, MP_SAMPLES * 4u);
}

static bool mpFail(int test, const char *words)
{
    s_mp.test = test;
    snprintf(s_mp.words, sizeof(s_mp.words), "%s", words);
    rd__log("mblur pass: off for the run (self-test %s): every motion blur keeps its swap",
            s_mp.words);
    return false;
}

bool rd__mblur_pass_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !mpTestWanted()) {
        return true; /* not asked here, nor a release candidate's bench: nothing to check */
    }
    s_mp.basic = false;
    if (g_rd.profile.fxDstLocal && g_rd.fs[RD_FS_FX_LOCAL].id && g_rd.layoutLocal.id) {
        s_mp.test = 2;
        snprintf(s_mp.words, sizeof(s_mp.words),
                 "not applicable: the motion blur reads SCENE by the local read in the open pass");
        rd__log("mblur pass: not applicable here (%s)", s_mp.words);
        return true;
    }
    if (!g_rd.profile.fxPlan || !g_rd.fs[RD_FS_FX_FRAME].id || rd__uber_on() ||
        g_rd.dstMode != RD_BLEND_EXACT_OFF) {
        return mpFail(0, "not run: no frame-size plan, no fx_frame_ps, or a blend in the shader");
    }
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id, display = rd_target(RD_TARGET_DISPLAY).id;
    RdTargetRec *t = rd__target_rec(scene);
    const RdTargetRec *dt = rd__target_rec(display);
    if (!t || !dt || !t->withDepth || !t->color.id || t->format != RHI_FMT_RGBA8_UNORM ||
        !dt->color.id) {
        return mpFail(0, "not run: no SCENE or DISPLAY target");
    }
    static RdFrame f;
    if (!mpBuildFrame(&f, scene, display, t->w, t->h, dt->w, dt->h)) {
        rd__frame_free(&f);
        return mpFail(0, "not run: could not build its frame");
    }
    /* the targets still owed their first clear: owed again afterwards
     * (rd_fog_early.c's rule) */
    static uint32_t owed[RD_MAX_TARGETS];
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        const RdTargetRec *o = &g_rd.targets[i];
        owed[i] = rd__target_live(o) && o->clearPending ? o->color.id : 0u;
    }
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    static uint8_t px0[MP_SAMPLES * 4], px1[MP_SAMPLES * 4];
    uint32_t drawn0 = 0, drawn1 = 0;
    const bool ran = mpRun(&f, t, false, px0, &drawn0) && mpRun(&f, t, true, px1, &drawn1);
    g_rd.msaaBlocked = wasBlocked;
    rd__frame_free(&f);
    if (s_mpRead.tex.id) {
        rhi_destroy_texture(s_mpRead.tex);
    }
    s_mpRead.tex = (RhiTexture){0};
    t->clearPending = 1; /* the next replay starts SCENE from its clear */
    RdTargetRec *dd = rd__target_rec(display);
    if (dd) {
        dd->clearPending = 1; /* and DISPLAY, not the self-test's cells */
    }
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *o = &g_rd.targets[i];
        if (owed[i] && rd__target_live(o) && o->color.id == owed[i]) {
            o->clearPending = 1;
        }
    }
    if (!ran) {
        return mpFail(0, "not run: a replay or the readback failed");
    }
    int first = -1, differ = 0, wide = 0, largest = 0;
    int sFirst = -1, sWide = 0, sLargest = 0; /* the shown picture after the tint */
    for (int k = 0; k < MP_SAMPLES; k++) {
        int d = 0, ds = 0;
        for (int ch = 0; ch < 3; ch++) {
            const int a = px0[k * 4 + ch], b = px1[k * 4 + ch];
            const int e = abs(a - b);
            const int es = abs(rd__mblur_pass_shown(a) - rd__mblur_pass_shown(b));
            d = e > d ? e : d;
            ds = es > ds ? es : ds;
        }
        d = px0[k * 4 + 3] != px1[k * 4 + 3] ? 255 : d; /* the alpha is As both ways */
        differ += d > 0;
        largest = d > largest ? d : largest;
        if (d > (int)RD_MP_GATE_LEVELS) {
            wide++;
            first = first < 0 ? k : first;
        }
        sLargest = ds > sLargest ? ds : sLargest;
        if (ds > (int)RD_MP_GATE_LEVELS) {
            sWide++;
            sFirst = sFirst < 0 ? k : sFirst;
        }
    }
    const bool asAsked = drawn1 >= 1u && drawn0 == 0u;
    if (wide == 0 && asAsked && sWide > 0) {
        /* SCENE within the gate, the shown picture not: refused; the
           bench's priced row may still draw it (s_mp.basic) */
        const uint8_t *a = px0 + sFirst * 4, *b = px1 + sFirst * 4;
        s_mp.basic = true;
        s_mp.test = 0;
        snprintf(s_mp.words, sizeof(s_mp.words),
                 "failed on the shown picture: %d of %d texels beyond %u level after the tint "
                 "%u/128, the largest by %d, first at texel %d %02X%02X%02X for %02X%02X%02X; "
                 "SCENE within the gate, the largest by %d",
                 sWide, MP_SAMPLES, RD_MP_GATE_LEVELS, RD_MP_SHOWN_TINT, sLargest, sFirst, b[0],
                 b[1], b[2], a[0], a[1], a[2], largest);
        rd__log("mblur pass: off for the run (self-test %s): every motion blur keeps its swap; "
                "the form's one-sided level grows through the effects after it, so its gate "
                "does not hold on the shown picture (a release candidate's bench may still "
                "price it)",
                s_mp.words);
        return false;
    }
    if (wide == 0 && asAsked) {
        s_mp.test = 1;
        snprintf(s_mp.words, sizeof(s_mp.words),
                 "passed: %d of %d texels of %ux%u differ, the largest by %d", differ, MP_SAMPLES,
                 t->tw, t->th, largest);
        rd__log("mblur pass: %s (self-test %s level; FIX %u, the gate %u)",
                rd__mblur_pass_asked() ? "on"
                                       : "off by default, the bench's priced row may draw it",
                s_mp.words, MP_FIX, RD_MP_GATE_LEVELS);
        return true;
    }
    char words[200];
    if (wide) {
        const uint8_t *a = px0 + first * 4, *b = px1 + first * 4;
        snprintf(words, sizeof(words),
                 "failed at texel %d of %d (%d beyond %u level, the largest by %d): "
                 "%02X%02X%02X%02X for %02X%02X%02X%02X%s",
                 first, MP_SAMPLES, wide, RD_MP_GATE_LEVELS, largest, b[0], b[1], b[2], b[3], a[0],
                 a[1], a[2], a[3], rd__mblur_pass_env() == 2 ? "; ICO_RD_MBLUR_PASS=sabotage" : "");
    } else {
        snprintf(words, sizeof(words),
                 "failed: the motion blur not drawn as asked (%u by the blend on, %u off)", drawn1,
                 drawn0);
    }
    return mpFail(0, words);
}
