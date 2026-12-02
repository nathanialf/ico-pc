/* rd_depth_alone.c: SCENE's depth copied without its stencil (rd_depth_alone.h
 * says what and why; docs/port/WORK_BUFFERS.md, "The depth copied without
 * its stencil").
 *
 *   rd__depth_alone_why   the gate, pure
 *   rd__depth_alone_pick  rd_core.c rd__depth_copy_take, at each copy:
 *                         whether its texture is the depth-alone one,
 *                         counted per run and 10 s block
 *   rd__depth_alone_selftest  sixteen depth and stencil values cleared in
 *                         areas of their own, copied whole both ways, the
 *                         three depths read back and compared (the file's
 *                         end)
 *
 * Nothing is drawn and no shader module or pipeline is made: the self-test
 * makes four small textures of its own and lets them go. */
#include "rd_depth_alone.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_thread.h"   /* rd__retire_texture */
#include "rd_rc_words.h" /* RD_RC_DEFAULT_WORDS */

static const char *const kWhy[RD_DA_WHY_COUNT] = {
    [RD_DA_WHY_NONE] = "without its stencil",
    [RD_DA_WHY_OFF] = ("off (ICO_RD_DEPTH_ALONE=0, a release's default, the loss ladder or "
                       "the bench's variant)"),
    [RD_DA_WHY_BACKEND] = "not Vulkan (the other backends copy both aspects)",
    [RD_DA_WHY_TEST] = "its self-test has not passed",
};

const char *rd__depth_alone_why_text(int why)
{
    return why >= 0 && why < RD_DA_WHY_COUNT ? kWhy[why] : "?";
}

int rd__depth_alone_why(int asked, int vulkan, int test)
{
    if (!asked) {
        return RD_DA_WHY_OFF;
    }
    if (!vulkan) {
        return RD_DA_WHY_BACKEND;
    }
    return test == 1 ? RD_DA_WHY_NONE : RD_DA_WHY_TEST;
}

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not decided */
    int force; /* the bench's: -1 none, 0, 1 */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    uint64_t taken, kept, why[RD_DA_WHY_COUNT];
    bool firstSaid, keptSaid[RD_DA_WHY_COUNT];
} s_da = {.env = -2, .asked = -1, .force = -1};

/* the 10 s block's (__atomic: the render thread adds, the window's line takes) */
static struct {
    uint64_t taken, kept, why[RD_DA_WHY_COUNT];
} s_blk;

int rd__depth_alone_env(const char *env)
{
    if (env == NULL) {
        if (s_da.env == -2) {
            const char *w = getenv("ICO_RD_DEPTH_ALONE"); /* the tests' word */
            s_da.env = w ? rd__depth_alone_env(w) : -1;   /* unset: no word (never NULL again) */
        }
        return s_da.env;
    }
    if (!env[0]) {
        return -1;
    }
    if (strcmp(env, "sabotage") == 0) {
        return 2;
    }
    if (strcmp(env, "1") == 0 || strcmp(env, "on") == 0) {
        return 1;
    }
    if (strcmp(env, "0") == 0 || strcmp(env, "off") == 0) {
        return 0;
    }
    return -1;
}

bool rd__depth_alone_asked(void)
{
    if (s_da.asked < 0) {
        const int e = rd__depth_alone_env(NULL);
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_da.asked = (e >= 1 || (e < 0 && RD_DEPTH_ALONE_DEFAULT)) && !lost ? 1 : 0;
        rd__log("depth alone: %s (%s): a depth copied for a pass to sample (the fog's, the "
                "lamps', the upscaler's capture) takes its depth aspect alone, the copy's "
                "stencil, which nothing reads, left undefined; the same bytes",
                s_da.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0                   ? "ICO_RD_DEPTH_ALONE=0"
                : e == 1                 ? "ICO_RD_DEPTH_ALONE=1"
                : e == 2                 ? "ICO_RD_DEPTH_ALONE=sabotage"
                : lost                   ? "the loss ladder: a start after a lost one"
                : RD_DEPTH_ALONE_DEFAULT ? RD_RC_DEFAULT_WORDS
                                         : "the build's default");
    }
    return s_da.asked != 0;
}

static bool vulkan(void)
{
    return g_rd.hasDevice && rhi_backend() == RHI_BACKEND_VULKAN;
}

static int whyNow(void)
{
    const int asked = s_da.force >= 0 ? s_da.force == 1 : rd__depth_alone_asked();
    return rd__depth_alone_why(asked, vulkan(), s_da.test);
}

bool rd__depth_alone_on(void)
{
    return whyNow() == RD_DA_WHY_NONE;
}

void rd__depth_alone_force(int v)
{
    s_da.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__depth_alone_test_state(const char **words)
{
    if (words) {
        *words = s_da.words[0] ? s_da.words : "not run";
    }
    return s_da.test;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

bool rd__depth_alone_pick(const char *name)
{
    const int why = whyNow();
    if (why == RD_DA_WHY_NONE) {
        s_da.taken++;
        blkAdd(&s_blk.taken, 1);
        if (!s_da.firstSaid) {
            s_da.firstSaid = true;
            rd__log("depth alone: a depth copied without its stencil, frame %u (%s; reported "
                    "once)",
                    g_rd.replayCounter, name ? name : "a depth copy");
        }
        return true;
    }
    s_da.kept++;
    s_da.why[why]++;
    blkAdd(&s_blk.kept, 1);
    blkAdd(&s_blk.why[why], 1);
    /* (a copy before the self-test's turn, the start-up checks' own, is not
       said: the self-test runs last of them) */
    if (why != RD_DA_WHY_OFF && !(why == RD_DA_WHY_TEST && s_da.test == 0) && !s_da.keptSaid[why]) {
        s_da.keptSaid[why] = true;
        rd__log("depth alone: a depth copy kept both aspects: %s (frame %u, %s; reported once "
                "for this reason)",
                kWhy[why], g_rd.replayCounter, name ? name : "a depth copy");
    }
    return false;
}

void rd__depth_alone_init(void)
{
    const int env = s_da.env;
    memset(&s_da, 0, sizeof(s_da));
    s_da.env = env;
    s_da.asked = -1;
    s_da.force = -1;
    memset(&s_blk, 0, sizeof(s_blk));
}

void rd__depth_alone_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t kept = __atomic_exchange_n(&s_blk.kept, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_DA_WHY_COUNT];
    for (int i = 0; i < RD_DA_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (taken + kept == 0 || (taken == 0 && kept == w[RD_DA_WHY_OFF])) {
        return; /* no copy, or every one off by choice: nothing to say each 10 s */
    }
    fprintf(stderr,
            "window: depth alone: %llu of %llu depth copies without their stencil (%llu with "
            "both aspects: %llu off, %llu not Vulkan, %llu its self-test not passed)\n",
            (unsigned long long)taken, (unsigned long long)(taken + kept), (unsigned long long)kept,
            (unsigned long long)w[RD_DA_WHY_OFF], (unsigned long long)w[RD_DA_WHY_BACKEND],
            (unsigned long long)w[RD_DA_WHY_TEST]);
}

void rd__depth_alone_text(char *out, size_t size)
{
    const char *words = NULL;
    (void)rd__depth_alone_test_state(&words);
    snprintf(out, size,
             "depth alone %s (self-test %s): %llu of %llu depth copies without their stencil",
             rd__depth_alone_on() ? "on" : "off", words, (unsigned long long)s_da.taken,
             (unsigned long long)(s_da.taken + s_da.kept));
}

void rd__depth_alone_counts(uint64_t *taken, uint64_t *kept)
{
    if (taken) {
        *taken = s_da.taken;
    }
    if (kept) {
        *kept = s_da.kept;
    }
}

/* ------------------------------------------------------------ the self-test
 * A D32F_S8 source of DA_W x DA_H filled by CLEAR loads in render areas of
 * their own: DA_STRIPES columns of DA_SW texels by DA_BANDS rows of DA_BH,
 * each its own depth (k / 32, exact in a float) and stencil; copied whole
 * into a twin with both aspects and into one made RHI_TEX_DEPTH_ALONE (under
 * the sabotage from one column to the right); the three depths read back
 * (RHI_ASPECT_DEPTH).  Passed: the source holds the values cleared, and both
 * copies are the source float for float. */

#define DA_SW 12u
#define DA_BH 20u
#define DA_STRIPES 8u
#define DA_BANDS 2u
#define DA_W (DA_SW * DA_STRIPES)
#define DA_H (DA_BH * DA_BANDS)

static float daDepth(uint32_t x, uint32_t y)
{
    return (float)(1u + x / DA_SW + DA_STRIPES * (y / DA_BH)) / 32.0f;
}

static bool daFail(const char *words)
{
    s_da.test = 2;
    snprintf(s_da.words, sizeof(s_da.words), "%s", words);
    rd__log("depth alone: off for the run (self-test %s): depth copies keep both aspects",
            s_da.words);
    return false;
}

static bool daRead(RhiTexture t, float *dst)
{
    uint32_t pitch = 0;
    const size_t size = (size_t)DA_W * DA_H * sizeof(float);
    if (!rhi_readback_texture(t, RHI_ASPECT_DEPTH, dst, size, &pitch)) {
        return false;
    }
    return pitch == DA_W * sizeof(float);
}

bool rd__depth_alone_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !rd__depth_alone_asked()) {
        return true; /* not asked here: nothing made, nothing to check */
    }
    s_da.test = 0;
    s_da.words[0] = '\0';
    if (!vulkan()) {
        return daFail("not run: under Vulkan alone");
    }
    if (!rhi_limits()->depthReadback) {
        return daFail("not run: the device's depth cannot be read back");
    }
    RhiTexture src = rhi_create_texture(&(RhiTextureDesc){DA_W, DA_H, 1, RHI_FMT_D32F_S8,
                                                          RHI_TEX_DEPTH_STENCIL | RHI_TEX_COPY_SRC,
                                                          "rd depth alone source", 0});
    RhiTexture col = rhi_create_texture(&(RhiTextureDesc){
        DA_W, DA_H, 1, RHI_FMT_RGBA8_UNORM, RHI_TEX_RENDER_TARGET, "rd depth alone colour", 0});
    RhiTexture both = rhi_create_texture(&(RhiTextureDesc){
        DA_W, DA_H, 1, RHI_FMT_D32F_S8, RHI_TEX_DEPTH_STENCIL | RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST,
        "rd depth alone both", 0});
    RhiTexture alone = rhi_create_texture(&(RhiTextureDesc){
        DA_W, DA_H, 1, RHI_FMT_D32F_S8,
        RHI_TEX_DEPTH_STENCIL | RHI_TEX_COPY_SRC | RHI_TEX_COPY_DST | RHI_TEX_DEPTH_ALONE,
        "rd depth alone copy", 0});
    const size_t n = (size_t)DA_W * DA_H;
    float *z[3] = {malloc(n * sizeof(float)), malloc(n * sizeof(float)), malloc(n * sizeof(float))};
    const bool sabotage = rd__depth_alone_env(NULL) == 2;
    const char *err = NULL;
    if (!src.id || !col.id || !both.id || !alone.id) {
        err = "not run: its textures could not be made";
    } else if (!z[0] || !z[1] || !z[2]) {
        err = "not run: no memory for its readbacks";
    }
    RhiState sSrc = RHI_STATE_UNDEFINED, sCol = RHI_STATE_UNDEFINED, sBoth = RHI_STATE_UNDEFINED,
             sAlone = RHI_STATE_UNDEFINED;
    if (!err) {
        RhiCommandList cl = rhi_begin_commands();
        if (!cl.id) {
            err = "not run: no command list";
        } else {
            rd__transition(cl, col, &sCol, RHI_STATE_RENDER_TARGET);
            rd__transition(cl, src, &sSrc, RHI_STATE_DEPTH_WRITE);
            for (uint32_t b = 0; b < DA_BANDS; b++) {
                for (uint32_t s = 0; s < DA_STRIPES; s++) {
                    RhiRenderPassDesc p;
                    memset(&p, 0, sizeof(p));
                    p.color[0].texture = col;
                    p.color[0].load = RHI_LOAD_DONT_CARE;
                    p.color[0].store = RHI_STORE_DONT_CARE;
                    p.colorCount = 1;
                    p.depth.texture = src;
                    p.depth.depthLoad = RHI_LOAD_CLEAR;
                    p.depth.stencilLoad = RHI_LOAD_CLEAR;
                    p.depth.clearDepth = daDepth(s * DA_SW, b * DA_BH);
                    p.depth.clearStencil = (uint8_t)(0x11u * (s + 1u) ^ (b ? 0xA5u : 0x5Au));
                    p.depth.store = RHI_STORE_STORE;
                    p.depth.stencilStore = RHI_STORE_STORE;
                    p.width = DA_W;
                    p.height = DA_H;
                    p.area = (RhiRect){(int32_t)(s * DA_SW), (int32_t)(b * DA_BH), DA_SW, DA_BH};
                    rhi_cmd_begin_render_pass(cl, &p);
                    rhi_cmd_end_render_pass(cl);
                }
            }
            rd__transition(cl, src, &sSrc, RHI_STATE_COPY_SRC);
            rd__transition(cl, both, &sBoth, RHI_STATE_COPY_DST);
            rd__transition(cl, alone, &sAlone, RHI_STATE_COPY_DST);
            rhi_cmd_copy_texture(cl, src, (RhiRect){0, 0, DA_W, DA_H}, both, 0, 0);
            if (sabotage) {
                rhi_cmd_copy_texture(cl, src, (RhiRect){1, 0, DA_W - 1u, DA_H}, alone, 0, 0);
            } else {
                rhi_cmd_copy_texture(cl, src, (RhiRect){0, 0, DA_W, DA_H}, alone, 0, 0);
            }
            rd__transition(cl, both, &sBoth, RHI_STATE_COPY_SRC);
            rd__transition(cl, alone, &sAlone, RHI_STATE_COPY_SRC);
            rhi_end_commands(cl);
            rhi_submit(cl);
            if (!daRead(src, z[0]) || !daRead(both, z[1]) || !daRead(alone, z[2])) {
                err = "not run: a readback failed";
            }
        }
    }
    char words[200];
    words[0] = '\0';
    for (size_t i = 0; i < n && !err && !words[0]; i++) {
        const uint32_t x = (uint32_t)(i % DA_W), y = (uint32_t)(i / DA_W);
        const float want = daDepth(x, y);
        const char *what = NULL;
        float got = 0.0f;
        if (memcmp(&z[0][i], &want, sizeof(float)) != 0) {
            what = "the source not as cleared";
            got = z[0][i];
        } else if (memcmp(&z[1][i], &want, sizeof(float)) != 0) {
            what = "the copy with both aspects";
            got = z[1][i];
        } else if (memcmp(&z[2][i], &want, sizeof(float)) != 0) {
            what = "the copy without the stencil";
            got = z[2][i];
        }
        if (what) {
            /* no brackets in the words: the tests read them up to the next ')' */
            snprintf(words, sizeof(words), "failed at texel %zu, %u %u, %s: %.6f for %.6f%s", i, x,
                     y, what, (double)got, (double)want,
                     sabotage ? ", ICO_RD_DEPTH_ALONE=sabotage" : "");
        }
    }
    for (int k = 0; k < 3; k++) {
        free(z[k]);
    }
    rd__retire_texture(src);
    rd__retire_texture(col);
    rd__retire_texture(both);
    rd__retire_texture(alone);
    if (err) {
        return daFail(err);
    }
    if (words[0]) {
        return daFail(words);
    }
    s_da.test = 1;
    snprintf(s_da.words, sizeof(s_da.words),
             "passed: %zu texels of a %ux%u depth, %u values cleared in areas of their own, the "
             "same in the copy without its stencil as in the one with both aspects",
             n, DA_W, DA_H, DA_STRIPES * DA_BANDS);
    rd__log("depth alone: on (self-test %s)", s_da.words);
    return true;
}
