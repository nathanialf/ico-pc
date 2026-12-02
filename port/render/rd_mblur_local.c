/* rd_mblur_local.c: the motion blur on the local read by its own entry,
 * fx_local_mblur_ps (rd_mblur_local.h says what and why).
 *
 * The module is made here (rd__mblur_local_init, from rd__lamps_init after
 * rd__mblur_spec_init) into g_rd.fs[RD_FS_FX_LOCAL_MBLUR], an entry past
 * the name table's count (rd_internal.h RD_FS_SLOTS), as rd_mblur_spec.c's
 * fx_mblur_ps; its pipelines take rd's layoutLocal (rd_pipeline.c
 * rd__fs_local_read). */
#include "rd_mblur_local.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_device_rows.h"
#include "rd_mblur_pass.h" /* rd__mblur_pass_build_frame: the self-test's frame */
#include "rd_mblur_spec.h" /* RD_MBLUR_SPEC_FIXED, _FREE; rd__mblur_spec_general_key */
#include "rd_replay.h"
#include "shader_consts.h"
#include "shaders_gen.h"
#include "rd_rc_words.h" /* RD_RC_DEFAULT_WORDS */

static const char *const kWhy[RD_ML_WHY_COUNT] = {
    [RD_ML_WHY_TAKEN] = "drawn by fx_local_mblur_ps",
    [RD_ML_WHY_OFF] = "off",
    [RD_ML_WHY_TEST] = "its self-test has not passed",
    [RD_ML_WHY_MODULE] = "no fx_local_mblur_ps module here",
    [RD_ML_WHY_KEY] = "not fx_local_ps's key, or a multisampled pass",
    [RD_ML_WHY_FLAGS] = ("a flag the entry holds otherwise (above 1x, the fades fold, DATE, no "
                         "blend or destination read, untextured) or an alpha test"),
    [RD_ML_WHY_PIPE] = "its pipeline not made",
};

const char *rd__mblur_local_why_text(int why)
{
    return why >= 0 && why < RD_ML_WHY_COUNT ? kWhy[why] : "?";
}

int rd__mblur_local_why(const IcoDrawCB *cb, const RdPipeKeyInt *key)
{
    if (key->fs != RD_FS_FX_LOCAL) {
        return RD_ML_WHY_KEY;
    }
    if ((cb->mode[0] & ~(uint32_t)RD_MBLUR_SPEC_FREE) != RD_MBLUR_SPEC_FIXED) {
        return RD_ML_WHY_FLAGS;
    }
    if (((cb->mode[2] >> 8) & 1u) != 0u) {
        return RD_ML_WHY_FLAGS; /* an alpha test: the twin holds none */
    }
    return RD_ML_WHY_TAKEN;
}

/* ------------------------------------------------------------ the mode */

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not read */
    int force; /* -1 none */
    int test;  /* -1 not run, 0 failed, 1 passed, 2 not applicable */
    char words[200];
    bool inSelftest, selfOn, sabotageNow, firstSaid;
    bool said[RD_ML_WHY_COUNT];
    uint32_t rReplay, rTaken, rSeen;
    int rWhy;
    uint64_t taken, seen;
} s_ml = {.env = -2, .asked = -1, .force = -1, .test = -1};

static struct {
    uint64_t taken;
    uint64_t why[RD_ML_WHY_COUNT];
} s_blk;

int rd__mblur_local_env(void)
{
    if (s_ml.env == -2) {
        const char *e = getenv("ICO_RD_MBLUR_LOCAL"); /* the tests' word: no config key */
        s_ml.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "sabotage") == 0                   ? 2
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_ml.env < 0) {
            rd__log("mblur local: ICO_RD_MBLUR_LOCAL=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_ml.env;
}

bool rd__mblur_local_asked(void)
{
    if (s_ml.asked < 0) {
        const int e = rd__mblur_local_env();
        const bool row = e < 0 && rd__device_value(RHI_DC_MBLUR_LOCAL) != 0;
        const bool rc = e < 0 && !row && RD_MBLUR_LOCAL_RC_DEFAULT;
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_ml.asked = (e >= 1 || row || rc) && !lost ? 1 : 0;
        rd__log("mblur local: %s (%s): the motion blur on the local read by its own entry "
                "(fx_local_mblur_ps: fx_local_ps without the above-1x kernel, the fades fold, "
                "DATE and the alpha test), the same bytes as fx_local_ps by its start-up "
                "self-test",
                s_ml.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0   ? "ICO_RD_MBLUR_LOCAL=0"
                : e == 1 ? "ICO_RD_MBLUR_LOCAL=1"
                : e == 2 ? "ICO_RD_MBLUR_LOCAL=sabotage"
                : lost   ? "the loss ladder: a start after a lost one"
                : row    ? "the device table's MBLUR_LOCAL"
                : rc     ? RD_RC_DEFAULT_WORDS
                         : "the build's default");
    }
    return s_ml.asked != 0;
}

static RhiShader module(void)
{
    return g_rd.fs[RD_FS_FX_LOCAL_MBLUR];
}

/* the local read's form is here (rd_fx_plan.c's condition) */
static bool localHere(void)
{
    return g_rd.profile.fxDstLocal && g_rd.fs[RD_FS_FX_LOCAL].id && g_rd.layoutLocal.id;
}

bool rd__mblur_local_on(void)
{
    if (s_ml.inSelftest) {
        return s_ml.selfOn;
    }
    if (!module().id || s_ml.test != 1) {
        return false;
    }
    if (s_ml.force >= 0) {
        return s_ml.force == 1;
    }
    return rd__mblur_local_asked();
}

void rd__mblur_local_force(int v)
{
    s_ml.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__mblur_local_test_state(const char **words)
{
    if (words) {
        *words = s_ml.words[0] ? s_ml.words : "not run";
    }
    return s_ml.test;
}

void rd__mblur_local_init(void)
{
    rd__mblur_local_shutdown(); /* a renderer made again without a shutdown */
    /* where the local form can draw: fx_local_ps made (not on OpenGL: no
     * GLSL for an input attachment) and the profile's local read */
    if (g_rd.hasDevice && rd__mblur_local_asked() && localHere() &&
        ico_find_shader(RD_MBLUR_LOCAL_NAME)) {
        g_rd.fs[RD_FS_FX_LOCAL_MBLUR] = rd__make_shader(RD_MBLUR_LOCAL_NAME);
        if (!g_rd.fs[RD_FS_FX_LOCAL_MBLUR].id) {
            rd__log("mblur local: fx_local_mblur_ps not made: fx_local_ps draws the motion blur");
        }
    }
}

void rd__mblur_local_shutdown(void)
{
    if (g_rd.fs[RD_FS_FX_LOCAL_MBLUR].id && g_rd.hasDevice) {
        rhi_destroy_shader(g_rd.fs[RD_FS_FX_LOCAL_MBLUR]);
    }
    g_rd.fs[RD_FS_FX_LOCAL_MBLUR] = (RhiShader){0};
}

/* the twin's key: the local form's own, another module */
static RdPipeKeyInt keyOf(const RdPipeKeyInt *k)
{
    RdPipeKeyInt s = *k;
    s.fs = RD_FS_FX_LOCAL_MBLUR;
    return s;
}

uint32_t rd__mblur_local_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n)
{
    if (!module().id || !rd__mblur_local_asked() || !localHere()) {
        return n;
    }
    RdPipeKeyInt k = rd__mblur_spec_general_key();
    k.fs = RD_FS_FX_LOCAL;
    k = keyOf(&k);
    return rd__add_pipe_key(out, max, n, &k);
}

/* ------------------------------------------------------------ the counts */

static void note(int why, const IcoDrawCB *cb)
{
    if (s_ml.rReplay != g_rd.replayCounter) {
        s_ml.rReplay = g_rd.replayCounter;
        s_ml.rTaken = s_ml.rSeen = 0;
        s_ml.rWhy = RD_ML_WHY_TAKEN;
    }
    s_ml.rSeen++;
    if (why == RD_ML_WHY_TAKEN) {
        s_ml.rTaken++;
    } else {
        s_ml.rWhy = why;
    }
    if (s_ml.inSelftest) {
        return; /* the self-test's replays: this replay's counts alone */
    }
    s_ml.seen++;
    if (why == RD_ML_WHY_TAKEN) {
        s_ml.taken++;
        __atomic_add_fetch(&s_blk.taken, 1, __ATOMIC_RELAXED);
        if (!s_ml.firstSaid) {
            s_ml.firstSaid = true;
            rd__log("mblur local: the motion blur drawn by fx_local_mblur_ps in the open pass, "
                    "frame %u (flags 0x%X, TEXA word 0x%X, FIX %u; reported once)",
                    g_rd.replayCounter, cb->mode[0], cb->mode[1], cb->blend[1]);
        }
        return;
    }
    __atomic_add_fetch(&s_blk.why[why], 1, __ATOMIC_RELAXED);
    if (why != RD_ML_WHY_OFF && !s_ml.said[why]) {
        s_ml.said[why] = true;
        rd__log("mblur local: a motion blur on the local read kept fx_local_ps: %s (frame %u, "
                "flags 0x%X; reported once for this reason)",
                kWhy[why], g_rd.replayCounter, cb->mode[0]);
    }
}

RhiPipeline rd__mblur_local_pipe(IcoDrawCB *cb, uint8_t post, const RdPipeKeyInt *key,
                                 RhiPipeline general, RdPipeKeyInt *spec, const RdPipeKeyInt **use)
{
    if (post != RD_POST_MOTION_BLUR || *use != key) {
        return general; /* not the motion blur, or another entry took it: not counted */
    }
    if (!s_ml.inSelftest && !rd__mblur_local_asked()) {
        return general; /* not asked: nothing counted (the 10 s line stays quiet) */
    }
    int why = RD_ML_WHY_TAKEN;
    if (!rd__mblur_local_on()) {
        why = s_ml.inSelftest || s_ml.force == 0 ? RD_ML_WHY_OFF
              : !module().id                     ? RD_ML_WHY_MODULE
                                                 : RD_ML_WHY_TEST;
    } else if (!module().id) {
        why = RD_ML_WHY_MODULE;
    } else if (g_rd.passSamples > 1) {
        why = RD_ML_WHY_KEY; /* rd__get_pipeline would turn it multisampled */
    } else {
        why = rd__mblur_local_why(cb, key);
    }
    if (why == RD_ML_WHY_TAKEN) {
        *spec = keyOf(key);
        const RhiPipeline p = rd__get_pipeline(spec);
        if (p.id) {
            *use = spec;
            if (s_ml.sabotageNow) {
                cb->blend[1] += 1u; /* the self-test's sabotage: another FIX */
            }
            note(why, cb);
            return p;
        }
        why = RD_ML_WHY_PIPE;
    }
    note(why, cb);
    return general;
}

void rd__mblur_local_replay(uint32_t *taken, uint32_t *seen, int *why)
{
    const bool now = s_ml.rReplay == g_rd.replayCounter;
    *taken = now ? s_ml.rTaken : 0u;
    *seen = now ? s_ml.rSeen : 0u;
    *why = now ? s_ml.rWhy : RD_ML_WHY_TAKEN;
}

void rd__mblur_local_counts(uint64_t *taken, uint64_t *seen)
{
    *taken = s_ml.taken;
    *seen = s_ml.seen;
}

int rd__mblur_local_line_text(char *buf, size_t n, uint64_t taken,
                              const uint64_t why[RD_ML_WHY_COUNT])
{
    char whyText[512] = "";
    size_t at = 0;
    uint64_t kept = 0;
    for (int i = 1; i < RD_ML_WHY_COUNT; i++) {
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
    return snprintf(buf, n,
                    "window: mblur local: %llu motion blurs on the local read by fx_local_mblur_ps "
                    "of %llu, %llu kept on fx_local_ps%s%s",
                    (unsigned long long)taken, (unsigned long long)(taken + kept),
                    (unsigned long long)kept, whyText, at ? ")" : "");
}

void rd__mblur_local_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    uint64_t why[RD_ML_WHY_COUNT];
    uint64_t kept = 0;
    for (int i = 0; i < RD_ML_WHY_COUNT; i++) {
        why[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
        kept += i ? why[i] : 0u;
    }
    if (taken + kept == 0 || (taken == 0 && why[RD_ML_WHY_OFF] == kept)) {
        return; /* no motion blur on the local read, or the entry off: nothing to say */
    }
    char line[768];
    (void)rd__mblur_local_line_text(line, sizeof(line), taken, why);
    fprintf(stderr, "%s\n", line);
}

/* ------------------------------------------------------------ the self-test
 * rd_mblur_pass.c's frame (cells into DISPLAY and into SCENE, list 7's
 * MotionBlur at FIX 36 over SCENE), replayed with the twin off (fx_local_ps)
 * and on, MSAA held off; every byte of SCENE read back after each.  It
 * passes when both replays drew the motion blur by the local read, the
 * second through the twin and the first not, and SCENE is the same bytes.
 * The sabotage gives the twin's draw FIX 37: the cells' contrast (Cs at
 * least 200 a channel over Cd at most 45) moves most texels by a level. */

static uint8_t *s_px[2];

static bool mlRun(const RdFrame *f, RdTargetRec *t, bool on, int arm, uint32_t *taken,
                  uint32_t *seen)
{
    s_ml.inSelftest = true;
    s_ml.selfOn = on;
    s_ml.sabotageNow = on && rd__mblur_local_env() == 2;
    const bool ok = rd__replay_frame(f, 0, false);
    int why = RD_ML_WHY_TAKEN;
    rd__mblur_local_replay(taken, seen, &why);
    s_ml.inSelftest = false;
    s_ml.selfOn = false;
    s_ml.sabotageNow = false;
    const size_t size = (size_t)t->tw * t->th * 4u;
    return ok && s_px[arm] &&
           rd__read_rhi_texture(t->color, &t->colorState, t->tw, t->th, s_px[arm], size);
}

static bool mlFail(int test, const char *words)
{
    s_ml.test = test;
    snprintf(s_ml.words, sizeof(s_ml.words), "%s", words);
    rd__log("mblur local: off for the run (self-test %s): fx_local_ps draws the motion blur",
            s_ml.words);
    return false;
}

bool rd__mblur_local_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !rd__mblur_local_asked()) {
        return true; /* not asked here: nothing to check */
    }
    if (!localHere()) {
        s_ml.test = 2;
        snprintf(s_ml.words, sizeof(s_ml.words),
                 "not applicable: no local read here (the motion blur takes the snapshot or the "
                 "constant blend)");
        rd__log("mblur local: not applicable here (%s)", s_ml.words);
        return true;
    }
    if (!module().id || !g_rd.profile.fxPlan || rd__uber_on() ||
        g_rd.dstMode != RD_BLEND_EXACT_OFF) {
        return mlFail(0, "not run: no fx_local_mblur_ps, no frame-size plan, or a blend in the "
                         "shader");
    }
    const uint32_t scene = rd_target(RD_TARGET_SCENE).id, display = rd_target(RD_TARGET_DISPLAY).id;
    RdTargetRec *t = rd__target_rec(scene);
    const RdTargetRec *dt = rd__target_rec(display);
    if (!t || !dt || !t->withDepth || !t->color.id || t->format != RHI_FMT_RGBA8_UNORM ||
        !dt->color.id || !t->tw || !t->th) {
        return mlFail(0, "not run: no SCENE or DISPLAY target");
    }
    static RdFrame f;
    if (!rd__mblur_pass_build_frame(&f, scene, display, t->w, t->h, dt->w, dt->h)) {
        rd__frame_free(&f);
        return mlFail(0, "not run: could not build its frame");
    }
    const size_t size = (size_t)t->tw * t->th * 4u;
    s_px[0] = (uint8_t *)malloc(size);
    s_px[1] = (uint8_t *)malloc(size);
    /* the targets still owed their first clear: owed again afterwards
     * (rd_fog_early.c's rule) */
    static uint32_t owed[RD_MAX_TARGETS];
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        const RdTargetRec *o = &g_rd.targets[i];
        owed[i] = o->live && o->clearPending ? o->color.id : 0u;
    }
    const bool wasBlocked = g_rd.msaaBlocked;
    g_rd.msaaBlocked = true;
    uint32_t taken0 = 0, seen0 = 0, taken1 = 0, seen1 = 0;
    const bool ran =
        mlRun(&f, t, false, 0, &taken0, &seen0) && mlRun(&f, t, true, 1, &taken1, &seen1);
    g_rd.msaaBlocked = wasBlocked;
    rd__frame_free(&f);
    t->clearPending = 1; /* the next replay starts SCENE from its clear */
    RdTargetRec *dd = rd__target_rec(display);
    if (dd) {
        dd->clearPending = 1; /* and DISPLAY, not the self-test's cells */
    }
    for (int i = 0; i < RD_MAX_TARGETS; i++) {
        RdTargetRec *o = &g_rd.targets[i];
        if (owed[i] && o->live && o->color.id == owed[i]) {
            o->clearPending = 1;
        }
    }
    size_t first = size, differ = 0;
    if (ran) {
        for (size_t k = 0; k < size; k += 4u) {
            if (memcmp(s_px[0] + k, s_px[1] + k, 4) != 0) {
                differ++;
                first = first == size ? k : first;
            }
        }
    }
    uint8_t a[4] = {0}, b[4] = {0};
    if (first < size) {
        memcpy(a, s_px[0] + first, 4);
        memcpy(b, s_px[1] + first, 4);
    }
    free(s_px[0]);
    free(s_px[1]);
    s_px[0] = s_px[1] = NULL;
    if (!ran) {
        return mlFail(0, "not run: a replay or the readback failed");
    }
    if (seen0 == 0u || seen1 == 0u || taken0 != 0u || taken1 == 0u) {
        char words[200];
        snprintf(words, sizeof(words),
                 "failed: the motion blur not drawn as asked by the local read (%u of %u by the "
                 "entry on, %u of %u off)",
                 taken1, seen1, taken0, seen0);
        return mlFail(0, words);
    }
    if (differ == 0u) {
        s_ml.test = 1;
        snprintf(s_ml.words, sizeof(s_ml.words),
                 "passed: every texel of %ux%u the same bytes, FIX %u by the local read", t->tw,
                 t->th, 36u);
        rd__log("mblur local: on (self-test %s)", s_ml.words);
        return true;
    }
    const uint32_t px = (uint32_t)(first / 4u);
    char words[200];
    snprintf(words, sizeof(words),
             "failed at texel %u, %u of %ux%u (%zu texels differ): %02X%02X%02X%02X for "
             "%02X%02X%02X%02X%s",
             px % t->tw, px / t->tw, t->tw, t->th, differ, b[0], b[1], b[2], b[3], a[0], a[1], a[2],
             a[3], rd__mblur_local_env() == 2 ? "; ICO_RD_MBLUR_LOCAL=sabotage" : "");
    return mlFail(0, words);
}
