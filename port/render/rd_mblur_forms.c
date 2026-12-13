/* rd_mblur_forms.c: the motion blur's cheaper forms by fx_mblur_forms_ps
 * (rd_mblur_forms.h says what, why and how exact).
 *
 *   rd__mblur_forms_gate  which hardware-tap forms a DrawCB allows, pure
 *   rd__mblur_forms_pipe  rd_replay.c doBlurSpriteDraw: the form word and
 *                         the twin's pipeline, counted
 *   rd__mblur_forms_selftest  fx_mblur_ps against the twin under each form
 *                         on the device (the file's end)
 *
 * The module is made here (rd__mblur_forms_init, from rd__lamps_init after
 * rd__mblur_spec_init) into g_rd.fs[RD_FS_FX_MBLUR_FORMS], an entry past the
 * name table's count (rd_internal.h RD_FS_SLOTS). */
#include "rd_mblur_forms.h"
#include "rd_check_record.h" /* the self-test's verdict kept between starts */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_device_rows.h" /* rd__device_value: MBLUR_TWO_TAPS */
#include "rd_mblur_spec.h"
#include "rd_post_cost.h"
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"
#include "rd_rc_words.h" /* RD_RC_DEFAULT_WORDS */

enum { F_DIRECT, F_TWO, F_ONE, F_COUNT };

static const char *const kForm[F_COUNT] = {"direct taps", "two hardware taps", "one hardware tap"};
static const char *const kEnv[F_COUNT] = {"ICO_RD_MBLUR_DIRECT", "ICO_RD_MBLUR_TWO",
                                          "ICO_RD_MBLUR_ONE"};

static struct {
    int env[F_COUNT];  /* rd__mblur_forms_word_env of each, read at init */
    long lost;         /* ICO_LOSS_ROW */
    int test[F_COUNT]; /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[F_COUNT][160];
    uint32_t replay, rDrawn, rSeen;
    uint64_t drawn, seen, two, one;
    bool saidDrawn, saidTwo, saidOne;
    char stateSaid[840];
} s_mf;

static struct {
    uint64_t drawn, seen, two, one;
} s_blk;

static int s_bench = -1; /* RD_MBF_BENCH_*, kept apart from s_mf (init clears it) */

int rd__mblur_forms_word_env(const char *v)
{
    if (!v || !v[0]) {
        return -1;
    }
    if (strcmp(v, "sabotage") == 0) {
        return 2;
    }
    return v[0] == '0' ? 0 : 1;
}

uint32_t rd__mblur_forms_gate(const IcoDrawCB *cb)
{
    const uint32_t fl = cb->mode[0];
    const uint32_t fmt = cb->mode[1] >> 8, texa = cb->mode[1] & 0xFFu;
    if ((fl & (uint32_t)RD_FXF_TEXTURED) == 0u || (fl & (uint32_t)RD_FXF_LINEAR) == 0u) {
        return 0u;
    }
    /* a texel alpha that filters: RGBA32's own byte, or RGB24's TA0 on every
       tap (no AEM: TEXA leaves no tap's alpha 0 for a black texel) */
    const bool alpha = fmt == 0u || (fmt == 1u && texa != (uint32_t)RD_TEXA_7F_81_AEM &&
                                     texa != (uint32_t)RD_TEXA_80_80_AEM);
    if (!alpha) {
        return 0u;
    }
    uint32_t forms = RD_MBF_TWO;
    /* ONE: a level of the texel moves the result by a level at most */
    const uint32_t tfx = (fl >> RD_FXF_TFX_SHIFT) & 3u;
    bool small = tfx == 1u;
    if (!small) {
        small =
            cb->col[0] <= 128u && cb->col[1] <= 128u && cb->col[2] <= 128u && cb->col[3] <= 128u;
    }
    const bool abe = (fl & (uint32_t)RD_FXF_ABE) != 0u;
    const bool lerp = cb->blend[0] == rd__alpha_register(RD_BLEND_LERP_FIX) && cb->blend[1] <= 128u;
    const bool pabeAlpha =
        (fl & (uint32_t)RD_FXF_PABE) != 0u && fmt == 0u && (fl & (uint32_t)RD_FXF_TCC) != 0u;
    if (small && (!abe || lerp) && !pabeAlpha) {
        forms |= RD_MBF_ONE;
    }
    return forms;
}

static bool lostOr(void)
{
    return s_mf.lost > 0;
}

static RhiShader module(void)
{
    return g_rd.fs[RD_FS_FX_MBLUR_FORMS];
}

/* asked, before the self-test: the bench's variant, the switch, the
   default (TWO: the device table's MBLUR_TWO_TAPS, then a release
   candidate's) */
static bool asked(int f)
{
    if (lostOr()) {
        return false;
    }
    if (s_bench == RD_MBF_BENCH_ALL_OFF) {
        return false;
    }
    if (s_bench == RD_MBF_BENCH_ONE_ON && f == F_ONE) {
        return true;
    }
    const int e = s_mf.env[f];
    bool v;
    if (e >= 0) {
        v = e >= 1;
    } else if (f == F_DIRECT) {
        v = RD_MBLUR_DIRECT_DEFAULT != 0;
    } else if (f == F_TWO) {
        v = rd__device_value(RHI_DC_MBLUR_TWO_TAPS) != 0 || RD_MBLUR_TWO_RC_DEFAULT;
    } else {
        v = false;
    }
    if (s_bench == RD_MBF_BENCH_TWO_FLIP && f == F_TWO) {
        v = !v;
    }
    return v;
}

static bool formOn(int f)
{
    return module().id && rd__mblur_spec_on() && asked(f) && s_mf.test[f] == 1;
}

bool rd__mblur_forms_on(uint32_t form)
{
    return form == RD_MBF_DIRECT ? formOn(F_DIRECT)
           : form == RD_MBF_TWO  ? formOn(F_TWO)
           : form == RD_MBF_ONE  ? formOn(F_ONE)
                                 : false;
}

bool rd__mblur_forms_ready(void)
{
    return module().id && rd__mblur_spec_on() && s_mf.test[F_DIRECT] == 1 && !lostOr();
}

int rd__mblur_forms_test_state(uint32_t form, const char **words)
{
    const int f = form == RD_MBF_TWO ? F_TWO : form == RD_MBF_ONE ? F_ONE : F_DIRECT;
    if (words) {
        *words = s_mf.words[f][0] ? s_mf.words[f] : "not run";
    }
    return s_mf.test[f];
}

static const struct {
    const char *name;
    RdFsId fs;
    uint32_t word;
} kOwn[3] = {
    {"fx_mblur_direct_ps", RD_FS_FX_MB_DIRECT, RD_MBF_DIRECT},
    {"fx_mblur_two_ps", RD_FS_FX_MB_TWO, RD_MBF_DIRECT | RD_MBF_TWO},
    {"fx_mblur_one_ps", RD_FS_FX_MB_ONE, RD_MBF_DIRECT | RD_MBF_ONE},
};

RdFsId rd__mblur_forms_fs_of(uint32_t word)
{
    for (int i = 0; i < 3; i++) {
        if (kOwn[i].word == word && g_rd.fs[kOwn[i].fs].id) {
            return kOwn[i].fs;
        }
    }
    return RD_FS_FX_MBLUR_FORMS;
}

const char *rd__mblur_forms_fs_name(uint32_t fs)
{
    for (int i = 0; i < 3; i++) {
        if ((uint32_t)kOwn[i].fs == fs) {
            return kOwn[i].name;
        }
    }
    return NULL;
}

RdPipeKeyInt rd__mblur_forms_key(void)
{
    RdPipeKeyInt k = rd__mblur_spec_key();
    k.fs = RD_FS_FX_MBLUR_FORMS;
    return k;
}

uint32_t rd__mblur_forms_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (!module().id || !g_rd.fs[RD_FS_FX_MBLUR].id || lostOr()) {
        return n;
    }
    const RdPipeKeyInt k = rd__mblur_forms_key();
    n = rd__add_pipe_key(out, max, n, &k);
    /* the direct taps' own entry, the default form */
    if (g_rd.fs[RD_FS_FX_MB_DIRECT].id) {
        RdPipeKeyInt d = k;
        d.fs = RD_FS_FX_MB_DIRECT;
        n = rd__add_pipe_key(out, max, n, &d);
    }
    return n;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

/* the rc bench's NO_DISPLAY and NO_SCENE rows in this entry (rd_post_cost.c
   leaves the draw's state as it is where rd__mblur_forms_ready) */
static uint32_t benchBits(void)
{
    const int m = rd__post_cost_mode();
    if (m == RD_PC_MB_NO_DISPLAY) {
        rd__post_cost_taken(m);
        return RD_MBF_NO_TEX;
    }
    if (m == RD_PC_MB_NO_SCENE) {
        rd__post_cost_taken(m);
        return RD_MBF_NO_DST;
    }
    return 0u;
}

RhiPipeline rd__mblur_forms_pipe(IcoDrawCB *cb, uint8_t post, RhiPipeline p, RdPipeKeyInt *forms,
                                 const RdPipeKeyInt **use)
{
    if (post != RD_POST_MOTION_BLUR || !*use || (*use)->fs != RD_FS_FX_MBLUR || !module().id) {
        return p; /* not the motion blur by fx_mblur_ps: not counted */
    }
    if (s_mf.replay != g_rd.replayCounter) {
        s_mf.replay = g_rd.replayCounter;
        s_mf.rDrawn = s_mf.rSeen = 0;
    }
    s_mf.rSeen++;
    s_mf.seen++;
    blkAdd(&s_blk.seen, 1);
    const uint32_t gate = rd__mblur_forms_gate(cb);
    const bool one = formOn(F_ONE) && (gate & RD_MBF_ONE) != 0u;
    const bool two = !one && formOn(F_TWO) && (gate & RD_MBF_TWO) != 0u;
    uint32_t w = (one ? RD_MBF_ONE : 0u) | (two ? RD_MBF_TWO : 0u);
    if (w || formOn(F_DIRECT)) {
        w |= RD_MBF_DIRECT; /* TWO and ONE ride on the direct addressing */
    }
    if (rd__mblur_forms_ready()) {
        w |= benchBits();
    }
    if (!w) {
        return p;
    }
    *forms = **use;
    forms->fs = (uint8_t)rd__mblur_forms_fs_of(w); /* a form alone: its own entry */
    const RhiPipeline q = rd__get_pipeline(forms);
    if (!q.id) {
        return p;
    }
    cb->aux0[0] = w;
    *use = forms;
    s_mf.rDrawn++;
    s_mf.drawn++;
    s_mf.two += two;
    s_mf.one += one;
    blkAdd(&s_blk.drawn, 1);
    blkAdd(&s_blk.two, two ? 1u : 0u);
    blkAdd(&s_blk.one, one ? 1u : 0u);
    if (!s_mf.saidDrawn || (two && !s_mf.saidTwo) || (one && !s_mf.saidOne)) {
        s_mf.saidDrawn = true;
        s_mf.saidTwo = s_mf.saidTwo || two;
        s_mf.saidOne = s_mf.saidOne || one;
        rd__log("mblur forms: the motion blur drawn by %s with %s, frame %u "
                "(flags 0x%X, TEXA word 0x%X, FIX %u, form word 0x%X; reported once a form)",
                one                   ? "one hardware tap of DISPLAY"
                : two                 ? "two hardware taps of DISPLAY"
                : (w & RD_MBF_DIRECT) ? "its taps addressed directly"
                                      : "the rc bench's row alone",
                rd__mblur_forms_fs_name(forms->fs) ? rd__mblur_forms_fs_name(forms->fs)
                                                   : RD_MBLUR_FORMS_NAME,
                g_rd.replayCounter, cb->mode[0], cb->mode[1], cb->blend[1], w);
    }
    return q;
}

void rd__mblur_forms_bench(int mode)
{
    s_bench = mode < 0 ? -1 : mode;
}

/* the state's line, when it changes */
static void stateNote(void)
{
    char line[sizeof(s_mf.stateSaid)];
    char part[F_COUNT][256];
    for (int f = 0; f < F_COUNT; f++) {
        const int e = s_mf.env[f];
        const char *how = lostOr()        ? "the loss ladder: a start after a lost one"
                          : s_bench >= 0  ? "the bench's variant"
                          : e == 0        ? "the switch 0"
                          : e == 1        ? "the switch 1"
                          : e == 2        ? "the switch sabotage"
                          : f == F_DIRECT ? "the build's default"
                          : f == F_TWO    ? (rd__device_value(RHI_DC_MBLUR_TWO_TAPS) != 0
                                                 ? "the device table's MBLUR_TWO_TAPS"
                                             : RD_MBLUR_TWO_RC_DEFAULT ? RD_RC_DEFAULT_WORDS
                                                                       : "the build's default: off")
                                          : "the build's default: off";
        snprintf(part[f], sizeof(part[f]), "%s %s (%s; self-test %s)", kForm[f],
                 formOn(f)  ? "on"
                 : asked(f) ? "asked, held"
                            : "off",
                 how, s_mf.words[f][0] ? s_mf.words[f] : "not run yet");
    }
    snprintf(line, sizeof(line), "%s; %s; %s%s", part[F_DIRECT], part[F_TWO], part[F_ONE],
             module().id ? "" : " (no fx_mblur_forms_ps module: fx_mblur_ps draws it)");
    if (strcmp(line, s_mf.stateSaid) != 0) {
        snprintf(s_mf.stateSaid, sizeof(s_mf.stateSaid), "%s", line);
        rd__log("mblur forms: the motion blur's forms by fx_mblur_forms_ps: %s", line);
    }
}

void rd__mblur_forms_init(void)
{
    rd__mblur_forms_shutdown();
    memset(&s_mf, 0, sizeof(s_mf));
    for (int f = 0; f < F_COUNT; f++) {
        s_mf.env[f] = rd__mblur_forms_word_env(getenv(kEnv[f])); /* the tests only */
    }
    const char *row = getenv("ICO_LOSS_ROW");
    s_mf.lost = row != NULL ? strtol(row, NULL, 10) : 0;
    s_mf.lost = s_mf.lost > 0 ? s_mf.lost : 0;
    if (g_rd.hasDevice && !lostOr() && g_rd.fs[RD_FS_FX_MBLUR].id &&
        ico_find_shader(RD_MBLUR_FORMS_NAME)) {
        g_rd.fs[RD_FS_FX_MBLUR_FORMS] = rd__make_shader(RD_MBLUR_FORMS_NAME);
        /* each form alone (fx_sprite.hlsl ICO_FX_MB_FORM) */
        for (int i = 0; i < 3; i++) {
            if (ico_find_shader(kOwn[i].name)) {
                g_rd.fs[kOwn[i].fs] = rd__make_shader(kOwn[i].name);
            }
        }
    }
    stateNote();
}

void rd__mblur_forms_shutdown(void)
{
    if (g_rd.fs[RD_FS_FX_MBLUR_FORMS].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_FX_MBLUR_FORMS]);
    }
    g_rd.fs[RD_FS_FX_MBLUR_FORMS] = (RhiShader){0};
    for (int i = 0; i < 3; i++) {
        if (g_rd.fs[kOwn[i].fs].id && g_rd.hasDevice) {
            rhi_destroy_shader(g_rd.fs[kOwn[i].fs]);
        }
        g_rd.fs[kOwn[i].fs] = (RhiShader){0};
    }
}

void rd__mblur_forms_counts(uint64_t *drawn, uint64_t *seen, uint64_t *two, uint64_t *one)
{
    *drawn = s_mf.drawn;
    *seen = s_mf.seen;
    *two = s_mf.two;
    *one = s_mf.one;
}

void rd__mblur_forms_replay(uint32_t *drawn, uint32_t *seen)
{
    const bool now = s_mf.replay == g_rd.replayCounter;
    *drawn = now ? s_mf.rDrawn : 0u;
    *seen = now ? s_mf.rSeen : 0u;
}

void rd__mblur_forms_line(void)
{
    const uint64_t drawn = __atomic_exchange_n(&s_blk.drawn, 0, __ATOMIC_RELAXED);
    const uint64_t seen = __atomic_exchange_n(&s_blk.seen, 0, __ATOMIC_RELAXED);
    const uint64_t two = __atomic_exchange_n(&s_blk.two, 0, __ATOMIC_RELAXED);
    const uint64_t one = __atomic_exchange_n(&s_blk.one, 0, __ATOMIC_RELAXED);
    if (seen == 0) {
        return;
    }
    fprintf(stderr,
            "window: mblur forms: %llu motion blurs by fx_mblur_forms_ps of %llu by fx_mblur_ps "
            "(%llu with two hardware taps of DISPLAY, %llu with one)\n",
            (unsigned long long)drawn, (unsigned long long)seen, (unsigned long long)two,
            (unsigned long long)one);
}

/* ------------------------------------------------------------ the self-test
 * The motion blur drawn by fx_mblur_ps (arm 0) and by fx_mblur_forms_ps
 * under DIRECT (arm 1), DIRECT with TWO (arm 2) and DIRECT with ONE (arm 3),
 * each from the same random DISPLAY over the same random destination (the
 * snapshot a copy of it), into one target re-filled before each arm, read
 * back; arms 1 and 2 against arm 0 byte for byte, arm 3 within a level.
 * MotionBlur's sprite (corners a quarter pixel before pixel 0, U and V from
 * a quarter texel, V over half the rows), TEX0 the frame's power of two
 * across (1024 at 816 GS pixels) by 512. */
#define MF_BANDS 5u
#define MF_ARMS 4u

static uint8_t mfLevel(uint32_t i, uint32_t seed)
{
    uint32_t x = i * 2654435761u + seed * 0x9E3779B9u + 0x2545F491u;
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return (uint8_t)(x >> 24);
}

typedef struct MfCase {
    const char *name;
    uint32_t w, h;     /* the target's texels */
    uint32_t gsW, gsH; /* its GS frame */
    float sx, sy;      /* the target's texels per GS pixel */
    uint32_t sw, sh;   /* DISPLAY's texels */
    float ssx, ssy;    /* DISPLAY's texels per GS texel (its rows half the frame's) */
} MfCase;

static uint32_t tex0W(uint32_t gsW)
{
    uint32_t t = 512u;
    while (t < gsW && t < 4096u) {
        t <<= 1u;
    }
    return t;
}

/* band b's DrawCB under arm a (sabotage: that arm's first band another
   RGBAQ) */
static void mfCb(IcoDrawCB *cb, uint32_t b, const MfCase *c, uint32_t arm, bool sabotage)
{
    static const struct {
        uint32_t flags;
        uint8_t rgba[4];
        uint32_t texa; /* TEXA mode | TEXFMT << 8 */
        uint32_t fix;
    } kBand[MF_BANDS] = {
        /* the motion blur itself (rc31: flags 0x1099, TEXA word 0x100, FIX 36) */
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_ABE | RD_FXF_DST,
         {128, 128, 128, 128},
         1u << 8,
         36},
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_S | RD_FXF_CLAMP_T |
             RD_FXF_ABE | RD_FXF_DST,
         {100, 128, 60, 128},
         0u,
         100},
        {RD_FXF_TEXTURED | (1u << RD_FXF_TFX_SHIFT) | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_FBA |
             RD_FXF_ABE | RD_FXF_DST,
         {200, 30, 90, 77},
         0u,
         64},
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_ABE | RD_FXF_DST, {128, 128, 128, 128}, 1u << 8, 36},
        {RD_FXF_TEXTURED | RD_FXF_TCC | RD_FXF_LINEAR | RD_FXF_CLAMP_S | RD_FXF_ABE | RD_FXF_DST,
         {128, 100, 128, 128},
         (uint32_t)RD_TEXA_7F_81_AEM | (1u << 8),
         0x7F},
    };

    memset(cb, 0, sizeof(*cb));
    const int32_t ox = (int32_t)(2048u - (c->gsW >> 1)), oy = (int32_t)(2048u - (c->gsH >> 1));
    for (int k = 0; k < 4; k++) {
        cb->col[k] = kBand[b].rgba[k];
    }
    if (sabotage && b == 0u) {
        cb->col[0] = 64u;
    }
    cb->mode[0] = kBand[b].flags;
    cb->mode[1] = kBand[b].texa;
    cb->mode[2] = 0u;
    cb->blend[0] = rd__alpha_register(RD_BLEND_LERP_FIX);
    cb->blend[1] = kBand[b].fix;
    cb->blend[2] = 1u;
    cb->param[0] = (float)(16 * ox - 4);
    cb->param[1] = (float)(16 * oy - 4);
    cb->param[2] = (float)(16 * ox - 4 + 16 * (int32_t)c->gsW);
    cb->param[3] = (float)(16 * oy - 4 + 16 * (int32_t)c->gsH);
    cb->uvRect[0] = 4.0f;
    cb->uvRect[1] = 4.0f;
    cb->uvRect[2] = 4.0f + 16.0f * (float)c->gsW;
    cb->uvRect[3] = 4.0f + 16.0f * (float)(c->gsH / 2u);
    cb->tex[0] = (float)tex0W(c->gsW);
    cb->tex[1] = 512.0f;
    cb->tex[2] = (float)c->sw;
    cb->tex[3] = (float)c->sh;
    cb->scale[0] = c->ssx;
    cb->scale[1] = c->ssy;
    rd__replay_blur_aux1(cb);
    if (arm > 0u) {
        const uint32_t gate = rd__mblur_forms_gate(cb);
        cb->aux0[0] = RD_MBF_DIRECT | (arm == 2u ? (gate & RD_MBF_TWO) : 0u) |
                      (arm == 3u ? (gate & RD_MBF_ONE) : 0u);
    }
}

typedef struct MfOut {
    const char *why;  /* not run */
    int bad[MF_ARMS]; /* the first texel beyond the arm's gate, -1 none */
    int largest[MF_ARMS];
    uint64_t differ[MF_ARMS];
    uint8_t got[4], want[4];
    bool skip
        [MF_ARMS]; /* a form's arm not drawn: not asked in this build (rd__mblur_forms_selftest) */
} MfOut;

/* one case, every arm; false with o->why when it could not run */
static bool mfRun(const MfCase *c, const int sabotage[MF_ARMS], MfOut *o, uint64_t *texels)
{
    const RhiFormat fmt = RHI_FMT_RGBA8_UNORM;
    const uint32_t usage = RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC |
                           RHI_TEX_COPY_DST | rd__dst_target_usage(fmt, NULL);
    const uint32_t a = rhi_limits()->copyRowPitchAlign ? rhi_limits()->copyRowPitchAlign : 1u;
    const uint32_t dPitch = (c->w * 4u + a - 1u) / a * a, sPitch = (c->sw * 4u + a - 1u) / a * a;
    const uint64_t dBytes = (uint64_t)dPitch * c->h, sBytes = (uint64_t)sPitch * c->sh;
    RhiTexture src = rhi_create_texture(
        &(RhiTextureDesc){c->sw, c->sh, 1, fmt, usage, "rd mblur forms test source", 0});
    RhiTexture copy = rhi_create_texture(
        &(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd mblur forms test snapshot", 0});
    RhiTexture dst =
        rhi_create_texture(&(RhiTextureDesc){c->w, c->h, 1, fmt, usage, "rd mblur forms test", 0});
    RhiBuffer up = rhi_create_buffer(
        &(RhiBufferDesc){dBytes + sBytes, RHI_BUF_COPY_SRC, RHI_MEM_UPLOAD, "rd mblur forms test"});
    uint8_t *m = up.id ? (uint8_t *)rhi_map_buffer(up) : NULL;
    const size_t backSize = (size_t)(c->w * 4u + 1024u) * c->h + 4096u;
    uint8_t *ref = malloc(backSize), *back = malloc(backSize);
    const RdPipeKeyInt ks = rd__mblur_spec_key(), kf = rd__mblur_forms_key();
    const RhiPipeline pipe[2] = {rd__get_pipeline(&ks), rd__get_pipeline(&kf)};
    o->why = NULL;
    uint32_t refPitch = 0;
    if (!src.id || !copy.id || !dst.id || !m || !ref || !back) {
        o->why = "no memory for its textures";
    } else if (!pipe[0].id || !pipe[1].id) {
        o->why = "its pipelines missing";
    } else {
        for (uint32_t y = 0; y < c->h; y++) {
            for (uint32_t x = 0; x < c->w * 4u; x++) {
                m[(size_t)y * dPitch + x] = mfLevel(y * c->w * 4u + x, 3u);
            }
        }
        for (uint32_t y = 0; y < c->sh; y++) {
            for (uint32_t x = 0; x < c->sw * 4u; x++) {
                m[dBytes + (size_t)y * sPitch + x] = mfLevel(y * c->sw * 4u + x, 4u);
            }
        }
        rhi_unmap_buffer(up);
        m = NULL;
    }
    RhiState ss = RHI_STATE_UNDEFINED, cs = RHI_STATE_UNDEFINED, ds = RHI_STATE_UNDEFINED;
    for (uint32_t arm = 0; !o->why && arm < MF_ARMS; arm++) {
        if (o->skip[arm]) {
            continue;
        }
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            o->why = "no command list";
            break;
        }
        rd__upload_textures(cl);
        if (arm == 0u) {
            rd__transition(cl, src, &ss, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, dBytes, sPitch, src, 0,
                                           (RhiRect){0, 0, c->sw, c->sh});
            rd__transition(cl, src, &ss, RHI_STATE_SHADER_READ);
            rd__transition(cl, copy, &cs, RHI_STATE_COPY_DST);
            rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, copy, 0, (RhiRect){0, 0, c->w, c->h});
            rd__transition(cl, copy, &cs, RHI_STATE_SHADER_READ);
        }
        const RdUniform frame = rd__frame_group_ex(c->gsW, c->gsH, (float)(2048u - (c->gsW >> 1)),
                                                   (float)(2048u - (c->gsH >> 1)),
                                                   1.0f / 16777216.0f, 1.0f, c->sx, c->sy);
        const RhiViewport vp = {0.0f, 0.0f, (float)c->w, (float)c->h, 0.0f, 1.0f};
        RhiBinding bd[3];
        memset(bd, 0, sizeof(bd));
        bd[0].slot = 1;
        bd[0].type = RHI_BIND_SAMPLED_TEXTURE;
        bd[0].texture = src;
        bd[0].aspect = RHI_ASPECT_COLOR;
        bd[1].slot = 1;
        bd[1].type = RHI_BIND_SAMPLER;
        /* the motion blur's own: bilinear magnified, nearest minified (the
           taps sample at LOD 0: a device that took the minifying filter
           there fails the test), REPEAT */
        bd[1].sampler =
            rd__sampler(RD_FILTER_LINEAR, RD_FILTER_NEAREST, RD_WRAP_REPEAT, RD_WRAP_REPEAT);
        bd[2].slot = 2;
        bd[2].type = RHI_BIND_SAMPLED_TEXTURE;
        bd[2].texture = copy;
        bd[2].aspect = RHI_ASPECT_COLOR;
        const RhiBindGroup g = rd__replay_bind_group(g_rd.layoutTex, bd, 3);
        if (!g.id || !frame.group.id) {
            o->why = "no bind group";
        }
        rd__transition(cl, dst, &ds, RHI_STATE_COPY_DST);
        rhi_cmd_copy_buffer_to_texture(cl, up, 0, dPitch, dst, 0, (RhiRect){0, 0, c->w, c->h});
        rd__transition(cl, dst, &ds, RHI_STATE_RENDER_TARGET);
        RhiRenderPassDesc p;
        memset(&p, 0, sizeof(p));
        p.color[0].texture = dst;
        p.color[0].load = RHI_LOAD_LOAD; /* the random destination */
        p.color[0].store = RHI_STORE_STORE;
        p.colorCount = 1;
        p.width = c->w;
        p.height = c->h;
        rhi_cmd_begin_render_pass(cl, &p);
        rhi_cmd_set_viewport(cl, &vp);
        for (uint32_t b = 0; !o->why && b < MF_BANDS; b++) {
            const uint32_t y0 = c->h * b / MF_BANDS, y1 = c->h * (b + 1u) / MF_BANDS;
            const RhiRect band = {0, (int32_t)y0, c->w, y1 - y0};
            rhi_cmd_set_scissor(cl, &band);
            IcoDrawCB cb;
            mfCb(&cb, b, c, arm, sabotage[arm] != 0);
            /* a form arm through the entry play binds for its word: the form's
               own where made (rd__mblur_forms_fs_of), else fx_mblur_forms_ps */
            RdPipeKeyInt kw = kf;
            kw.fs = (uint8_t)rd__mblur_forms_fs_of(cb.aux0[0]);
            const RhiPipeline pw = arm ? rd__get_pipeline(&kw) : pipe[0];
            if (!pw.id) {
                o->why = "its pipelines missing";
                break;
            }
            const RdPipeKeyInt *key = arm ? &kw : &ks;
            rd__set_pipeline(cl, pw, key);
            rd__bind_uniform(cl, 0, frame);
            rd__bind_uniform(cl, 1, rd__draw_group(&cb));
            rhi_cmd_set_bind_group(cl, 2, g);
            rhi_cmd_draw(cl, 3, 0, 1);
        }
        rhi_cmd_end_render_pass(cl);
        rd__transition(cl, dst, &ds, RHI_STATE_COPY_SRC);
        rhi_end_commands(cl);
        rhi_submit(cl);
        rhi_wait_idle();
        uint32_t rp = 0;
        uint8_t *into = arm == 0u ? ref : back;
        if (!o->why && (!rhi_readback_texture(dst, RHI_ASPECT_COLOR, into, backSize, &rp) ||
                        rp < c->w * 4u || (size_t)rp * c->h > backSize)) {
            o->why = "its readback failed";
        }
        if (arm == 0u) {
            refPitch = rp;
            continue;
        }
        const int gate = arm == 3u   ? (int)RD_MBF_ONE_GATE_LEVELS
                         : arm == 2u ? (int)RD_MBF_TWO_GATE_LEVELS
                                     : 0;
        for (uint32_t i = 0; !o->why && i < c->w * c->h; i++) {
            const uint32_t x = i % c->w, y = i / c->w;
            const uint8_t *w0 = ref + (size_t)y * refPitch + x * 4u;
            const uint8_t *w1 = back + (size_t)y * rp + x * 4u;
            int d = 0;
            for (int ch = 0; ch < 4; ch++) {
                const int e = abs((int)w0[ch] - (int)w1[ch]);
                d = e > d ? e : d;
            }
            o->differ[arm] += d > 0;
            o->largest[arm] = d > o->largest[arm] ? d : o->largest[arm];
            if (d > gate && o->bad[arm] < 0) {
                o->bad[arm] = (int)i;
                memcpy(o->want, w0, 4);
                memcpy(o->got, w1, 4);
            }
        }
    }
    if (!o->why) {
        *texels += (uint64_t)c->w * c->h;
    }
    if (m) {
        rhi_unmap_buffer(up);
    }
    rhi_wait_idle();
    if (src.id) {
        rhi_destroy_texture(src);
    }
    if (copy.id) {
        rhi_destroy_texture(copy);
    }
    if (dst.id) {
        rhi_destroy_texture(dst);
    }
    if (up.id) {
        rhi_destroy_buffer(up);
    }
    free(ref);
    free(back);
    return o->why == NULL;
}

bool rd__mblur_forms_selftest(void)
{
    for (int f = 0; f < F_COUNT; f++) {
        s_mf.test[f] = 0;
        s_mf.words[f][0] = '\0';
    }
    if (!g_rd.inited || !g_rd.hasDevice || !module().id || !rd__mblur_spec_on() || lostOr()) {
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    MfCase cases[4] = {
        {"own", 0, 0, 0, 0, 1.0f, 1.0f, 0, 0, 1.0f, 1.0f},
        {"p4xl", 3042, 1440, 816, 448, 3042.0f / 816.0f, 1440.0f / 448.0f, 3040, 1440,
         3040.0f / 816.0f, 1440.0f / 224.0f},
        {"2x", 192, 112, 96, 56, 2.0f, 2.0f, 192, 56, 2.0f, 2.0f},
        {"1x", 96, 56, 96, 56, 1.0f, 1.0f, 96, 28, 1.0f, 1.0f},
    };
    const RdTargetRec *sc = rd__target_rec(rd_target(RD_TARGET_SCENE).id);
    const RdTargetRec *dc = rd__target_rec(rd_target(RD_TARGET_DISPLAY).id);
    const bool own = sc && dc && sc->color.id && dc->color.id && sc->tw && sc->th && sc->w &&
                     sc->h && dc->tw && dc->th && sc->sx > 0.0f && sc->sy > 0.0f && dc->sx > 0.0f &&
                     dc->sy > 0.0f && sc->ox == 0.0f && dc->ox == 0.0f;
    if (own) {
        cases[0] = (MfCase){"own",  sc->tw, sc->th, sc->w,  sc->h, sc->sx,
                            sc->sy, dc->tw, dc->th, dc->sx, dc->sy};
    }
    int sabotage[MF_ARMS] = {0, s_mf.env[F_DIRECT] == 2, s_mf.env[F_TWO] == 2,
                             s_mf.env[F_ONE] == 2};
    uint64_t texels = 0;
    MfOut o;
    memset(&o, 0, sizeof(o));
    for (uint32_t a = 0; a < MF_ARMS; a++) {
        o.bad[a] = -1;
    }
    /* a release draws only the arms of the forms it asks for (the direct taps
       alone by default); a release candidate draws every arm, so its bench
       can turn on a form the start did not ask for */
    bool anyAsked = false;
    for (int f = 0; f < F_COUNT; f++) {
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
        o.skip[f + 1] = false;
#else
        o.skip[f + 1] = !asked(f);
#endif
        anyAsked = anyAsked || !o.skip[f + 1];
    }
    if (!anyAsked) {
        for (int f = 0; f < F_COUNT; f++) {
            snprintf(s_mf.words[f], sizeof(s_mf.words[f]), "not run: no form asked for");
        }
        stateNote();
        return true; /* not asked here: nothing to check */
    }
    /* the record (rd_check_record.h): the own case's SCENE and DISPLAY sizes, the blend's form
       and the arms drawn (the forms asked for in a release); its detail each form's verdict
       (0 its arm not drawn, 1 passed, 2 failed, 3 riding on failed direct taps) */
    char ckIn[200], ckWas[120], ckDetail[32];
    rd__ckr_targets(ckIn, sizeof(ckIn));
    {
        const size_t n = strlen(ckIn);
        snprintf(ckIn + n, sizeof(ckIn) - n, ", arms drawn %d%d%d", !o.skip[1], !o.skip[2],
                 !o.skip[3]);
    }
    const int ckRec =
        rd__ckr_front("mblur forms", ckIn, ckWas, sizeof(ckWas), ckDetail, sizeof(ckDetail));
    int ckF[F_COUNT];
    if (ckRec != RD_CKR_RUN &&
        sscanf(ckDetail, "forms %d %d %d", &ckF[0], &ckF[1], &ckF[2]) == F_COUNT) {
        const char *tail = strstr(ckWas, " on ");
        for (int f = 0; f < F_COUNT; f++) {
            s_mf.test[f] = ckF[f] == 1 ? 1 : ckF[f] == 0 ? 0 : 2;
            snprintf(s_mf.words[f], sizeof(s_mf.words[f]), "%s%s",
                     ckF[f] == 0   ? "not run: not asked for, its arm not drawn"
                     : ckF[f] == 1 ? "passed"
                     : ckF[f] == 3 ? "not taken: the direct taps it rides on failed"
                                   : "failed",
                     ckF[f] == 1 || ckF[f] == 2 ? (tail ? tail : "") : "");
        }
        stateNote();
        return s_mf.test[F_DIRECT] == 1;
    }
    const char *why = NULL;
    uint32_t at = 0;
    int badCase[MF_ARMS] = {-1, -1, -1, -1};
    for (uint32_t i = own ? 0u : 1u; i < 4u && !why; i++) {
        int before[MF_ARMS];
        memcpy(before, o.bad, sizeof(before));
        at = i;
        if (!mfRun(&cases[i], sabotage, &o, &texels)) {
            why = o.why;
        }
        for (uint32_t a = 1; a < MF_ARMS; a++) {
            if (before[a] < 0 && o.bad[a] >= 0) {
                badCase[a] = (int)i;
            }
        }
    }
    for (int f = 0; f < F_COUNT; f++) {
        const uint32_t arm = (uint32_t)f + 1u;
        if (o.skip[arm]) {
            s_mf.test[f] = 0;
            snprintf(s_mf.words[f], sizeof(s_mf.words[f]),
                     "not run: not asked for, its arm not drawn");
        } else if (why) {
            s_mf.test[f] = 2;
            snprintf(s_mf.words[f], sizeof(s_mf.words[f]), "not run: %s, case %s", why,
                     cases[at].name);
        } else if (o.bad[arm] < 0 && !(f > F_DIRECT && o.bad[1] >= 0)) {
            s_mf.test[f] = 1;
            snprintf(s_mf.words[f], sizeof(s_mf.words[f]),
                     "passed: %llu of %llu texels apart, the largest by %d, the gate %u",
                     (unsigned long long)o.differ[arm], (unsigned long long)texels, o.largest[arm],
                     f == F_ONE   ? RD_MBF_ONE_GATE_LEVELS
                     : f == F_TWO ? RD_MBF_TWO_GATE_LEVELS
                                  : 0u);
        } else if (o.bad[arm] < 0) {
            s_mf.test[f] = 2;
            snprintf(s_mf.words[f], sizeof(s_mf.words[f]),
                     "not taken: the direct taps it rides on failed");
        } else {
            s_mf.test[f] = 2;
            const int bc = badCase[arm] >= 0 ? badCase[arm] : 0;
            snprintf(s_mf.words[f], sizeof(s_mf.words[f]),
                     "failed at texel %d of case %s, %llu texels apart, the largest by %d%s",
                     o.bad[arm], cases[bc].name, (unsigned long long)o.differ[arm], o.largest[arm],
                     sabotage[arm] ? ", the switch sabotage" : "");
        }
    }
    rd__log("mblur forms: self-test at %ux%u (%s) and %s more cases, five bands each: direct "
            "taps %s; two hardware taps %s; one hardware tap %s",
            own ? cases[0].w : 0u, own ? cases[0].h : 0u,
            own ? "SCENE's own size" : "SCENE not made yet", own ? "three" : "two",
            s_mf.words[F_DIRECT], s_mf.words[F_TWO], s_mf.words[F_ONE]);
    if (!why) {
        int code[F_COUNT];
        bool anyPassed = false;
        for (int f = 0; f < F_COUNT; f++) {
            code[f] = o.skip[f + 1]                                 ? 0
                      : s_mf.test[f] == 1                           ? 1
                      : strncmp(s_mf.words[f], "not taken", 9) == 0 ? 3
                                                                    : 2;
            anyPassed = anyPassed || code[f] == 1;
        }
        snprintf(ckDetail, sizeof(ckDetail), "forms %d %d %d", code[0], code[1], code[2]);
        rd__ckr_keep("mblur forms", ckIn, anyPassed, ckDetail);
    }
    stateNote();
    return s_mf.test[F_DIRECT] == 1;
}
