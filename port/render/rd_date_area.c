/* rd_date_area.c: the DATE snapshot's pass over the texels it takes alone
 * (rd_date_area.h says what, why and why exact; docs/port/WORK_BUFFERS.md,
 * "The DATE snapshot's pass over its area").
 *
 *   rd__date_area_why, _form  the gate and the pass's area, pure
 *   rd__date_area_pass  rd_date_cut.c rd__date_snapshot: the pass over its
 *                       area, counted per run and 10 s block
 *   rd__date_area_selftest  two R8 targets cleared to 128, date_snap_ps
 *                       from sixteen alpha stripes over a part both ways,
 *                       read back and compared (the file's end)
 *
 * No shader module of its own: the self-test draws date_snap_ps's pipeline,
 * the one the snapshot draws, and lets its three small textures go. */
#include "rd_date_area.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "shader_consts.h" /* IcoDrawCB */
#include "rd_thread.h"     /* rd__retire_texture */
#include "rd_rc_words.h"   /* RD_RC_DEFAULT_WORDS */

static const char *const kWhy[RD_DTA_WHY_COUNT] = {
    [RD_DTA_WHY_NONE] = "over its area",
    [RD_DTA_WHY_OFF] = ("off (ICO_RD_DATE_AREA=0, a release's default, the loss ladder or the "
                        "bench's variant)"),
    [RD_DTA_WHY_BACKEND] = "not Vulkan (the other backends ignore a render area)",
    [RD_DTA_WHY_TEST] = "its self-test has not passed",
};

const char *rd__date_area_why_text(int why)
{
    return why >= 0 && why < RD_DTA_WHY_COUNT ? kWhy[why] : "?";
}

int rd__date_area_why(int asked, int vulkan, int test)
{
    if (!asked) {
        return RD_DTA_WHY_OFF;
    }
    if (!vulkan) {
        return RD_DTA_WHY_BACKEND;
    }
    return test == 1 ? RD_DTA_WHY_NONE : RD_DTA_WHY_TEST;
}

bool rd__date_area_form(RhiRenderPassDesc *p, RhiRect take, bool sabotage)
{
    if (!p || p->colorCount == 0u || take.w == 0u || take.h == 0u || take.x < 0 || take.y < 0 ||
        (uint64_t)(uint32_t)take.x + take.w > p->width ||
        (uint64_t)(uint32_t)take.y + take.h > p->height) {
        return false;
    }
    if (sabotage) {
        take.x += 1; /* one texel right: take's first column left as it was */
        if ((uint64_t)(uint32_t)take.x + take.w > p->width) {
            take.w = p->width - (uint32_t)take.x;
        }
        if (take.w == 0u) {
            return false;
        }
    }
    p->area = take;
    p->color[0].load = RHI_LOAD_DONT_CARE;
    return true;
}

static struct {
    int env;   /* -2 not read */
    int asked; /* -1 not decided */
    int force; /* the bench's: -1 none, 0, 1 */
    int test;  /* 0 not run, 1 passed, 2 failed or not run with a reason */
    char words[240];
    uint64_t taken, part, kept, why[RD_DTA_WHY_COUNT];
    bool firstSaid, keptSaid[RD_DTA_WHY_COUNT];
} s_dta = {.env = -2, .asked = -1, .force = -1};

/* the 10 s block's (__atomic: the render thread adds, the window's line takes) */
static struct {
    uint64_t taken, part, kept, why[RD_DTA_WHY_COUNT], texels, whole;
} s_blk;

int rd__date_area_env(const char *env)
{
    if (env == NULL) {
        if (s_dta.env == -2) {
            const char *w = getenv("ICO_RD_DATE_AREA"); /* the tests' word */
            s_dta.env = w ? rd__date_area_env(w) : -1;  /* unset: no word (never NULL again) */
        }
        return s_dta.env;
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

bool rd__date_area_asked(void)
{
    if (s_dta.asked < 0) {
        const int e = rd__date_area_env(NULL);
        const char *lr = getenv("ICO_LOSS_ROW");
        const bool lost = e < 0 && lr != NULL && strtol(lr, NULL, 10) > 0;
        s_dta.asked = (e >= 1 || (e < 0 && RD_DATE_AREA_DEFAULT)) && !lost ? 1 : 0;
        rd__log("date area: %s (%s): the DATE snapshot's pass over the texels it takes alone, "
                "its colour not loaded (a tile-based GPU loads and stores the tiles of its "
                "render area alone); the same bytes",
                s_dta.asked ? "asked, held until its start-up self-test passes" : "off",
                e == 0                 ? "ICO_RD_DATE_AREA=0"
                : e == 1               ? "ICO_RD_DATE_AREA=1"
                : e == 2               ? "ICO_RD_DATE_AREA=sabotage"
                : lost                 ? "the loss ladder: a start after a lost one"
                : RD_DATE_AREA_DEFAULT ? RD_RC_DEFAULT_WORDS
                                       : "the build's default");
    }
    return s_dta.asked != 0;
}

static bool vulkan(void)
{
    return g_rd.hasDevice && rhi_backend() == RHI_BACKEND_VULKAN;
}

static int whyNow(void)
{
    const int asked = s_dta.force >= 0 ? s_dta.force == 1 : rd__date_area_asked();
    return rd__date_area_why(asked, vulkan(), s_dta.test);
}

bool rd__date_area_on(void)
{
    return whyNow() == RD_DTA_WHY_NONE;
}

void rd__date_area_force(int v)
{
    s_dta.force = v < 0 ? -1 : (v ? 1 : 0);
}

int rd__date_area_test_state(const char **words)
{
    if (words) {
        *words = s_dta.words[0] ? s_dta.words : "not run";
    }
    return s_dta.test;
}

static void blkAdd(uint64_t *v, uint64_t n)
{
    __atomic_fetch_add(v, n, __ATOMIC_RELAXED);
}

bool rd__date_area_pass(RhiRenderPassDesc *p, RhiRect take)
{
    const uint64_t whole = (uint64_t)p->width * p->height;
    int why = whyNow();
    if (why == RD_DTA_WHY_NONE && rd__date_area_form(p, take, false)) {
        const bool part = (uint64_t)take.w * take.h < whole;
        s_dta.taken++;
        s_dta.part += part ? 1u : 0u;
        blkAdd(&s_blk.taken, 1);
        blkAdd(&s_blk.part, part ? 1u : 0u);
        blkAdd(&s_blk.texels, (uint64_t)take.w * take.h);
        blkAdd(&s_blk.whole, whole);
        if (!s_dta.firstSaid) {
            s_dta.firstSaid = true;
            rd__log("date area: the first DATE snapshot over its area, frame %u, %ux%u at %d,%d "
                    "of %ux%u (reported once)",
                    g_rd.replayCounter, take.w, take.h, take.x, take.y, p->width, p->height);
        }
        return true;
    }
    if (why == RD_DTA_WHY_NONE) {
        why = RD_DTA_WHY_TEST; /* an area the form refuses: cannot happen (take is in the pass) */
    }
    s_dta.kept++;
    s_dta.why[why]++;
    blkAdd(&s_blk.kept, 1);
    blkAdd(&s_blk.why[why], 1);
    blkAdd(&s_blk.texels, whole); /* the whole target its render area */
    blkAdd(&s_blk.whole, whole);
    if (why != RD_DTA_WHY_OFF && !(why == RD_DTA_WHY_TEST && s_dta.test == 0) &&
        !s_dta.keptSaid[why]) {
        s_dta.keptSaid[why] = true;
        rd__log("date area: a DATE snapshot over the whole target, loaded: %s (frame %u; "
                "reported once for this reason)",
                kWhy[why], g_rd.replayCounter);
    }
    return false;
}

void rd__date_area_init(void)
{
    const int env = s_dta.env;
    memset(&s_dta, 0, sizeof(s_dta));
    s_dta.env = env;
    s_dta.asked = -1;
    s_dta.force = -1;
    memset(&s_blk, 0, sizeof(s_blk));
}

void rd__date_area_line(void)
{
    const uint64_t taken = __atomic_exchange_n(&s_blk.taken, 0, __ATOMIC_RELAXED);
    const uint64_t part = __atomic_exchange_n(&s_blk.part, 0, __ATOMIC_RELAXED);
    const uint64_t kept = __atomic_exchange_n(&s_blk.kept, 0, __ATOMIC_RELAXED);
    const uint64_t texels = __atomic_exchange_n(&s_blk.texels, 0, __ATOMIC_RELAXED);
    const uint64_t whole = __atomic_exchange_n(&s_blk.whole, 0, __ATOMIC_RELAXED);
    uint64_t w[RD_DTA_WHY_COUNT];
    for (int i = 0; i < RD_DTA_WHY_COUNT; i++) {
        w[i] = __atomic_exchange_n(&s_blk.why[i], 0, __ATOMIC_RELAXED);
    }
    if (taken + kept == 0 || (taken == 0 && kept == w[RD_DTA_WHY_OFF])) {
        return; /* no snapshot, or every one off by choice: nothing to say each 10 s */
    }
    fprintf(stderr,
            "window: date area: %llu of %llu DATE snapshots over their area, not loaded (%llu of "
            "them a part of the target; %llu over the whole target, loaded: %llu off, %llu not "
            "Vulkan, %llu its self-test not passed); %.2f of %.2f M texels in the passes' "
            "areas\n",
            (unsigned long long)taken, (unsigned long long)(taken + kept), (unsigned long long)part,
            (unsigned long long)kept, (unsigned long long)w[RD_DTA_WHY_OFF],
            (unsigned long long)w[RD_DTA_WHY_BACKEND], (unsigned long long)w[RD_DTA_WHY_TEST],
            (double)texels / 1e6, (double)whole / 1e6);
}

void rd__date_area_text(char *out, size_t size)
{
    const char *words = NULL;
    (void)rd__date_area_test_state(&words);
    snprintf(out, size,
             "date area %s (self-test %s): %llu of %llu DATE snapshots over their area, %llu of "
             "them a part of the target",
             rd__date_area_on() ? "on" : "off", words, (unsigned long long)s_dta.taken,
             (unsigned long long)(s_dta.taken + s_dta.kept), (unsigned long long)s_dta.part);
}

void rd__date_area_counts(uint64_t *taken, uint64_t *part, uint64_t *kept)
{
    if (taken) {
        *taken = s_dta.taken;
    }
    if (part) {
        *part = s_dta.part;
    }
    if (kept) {
        *kept = s_dta.kept;
    }
}

/* ------------------------------------------------------------ the self-test
 * A source of DTA_W x DTA_H RGBA8 filled by CLEAR loads in render areas of
 * their own: DTA_STRIPES columns of DTA_SW texels by DTA_BANDS rows of
 * DTA_BH, each its own alpha (kAlpha: both sides of 128, its edges among
 * them); two R8 targets cleared whole to 128; date_snap_ps drawn into one
 * the snapshot's old way (the whole target loaded, the scissor kTake) and
 * into the other by rd__date_area_form (under the sabotage one texel
 * right); both read back.  Passed: the old one holds 255 or 0 by the
 * source's alpha MSB inside kTake and 128 outside, and the area's is the
 * old one's, texel for texel. */

#define DTA_SW 12u
#define DTA_BH 20u
#define DTA_STRIPES 8u
#define DTA_BANDS 2u
#define DTA_W (DTA_SW * DTA_STRIPES)
#define DTA_H (DTA_BH * DTA_BANDS)

/* odd offsets and sizes, across stripes and bands, inside the target */
static const RhiRect kTake = {13, 7, 61, 27};

static const uint8_t kAlpha[DTA_STRIPES * DTA_BANDS] = {
    0x00, 0x7F, 0x80, 0xFF, 0x40, 0xC0, 0x01, 0xFE, 0x81, 0x7E, 0x20, 0xA0, 0x60, 0xE0, 0x10, 0x90};

static uint8_t dtaAlpha(uint32_t x, uint32_t y)
{
    return kAlpha[x / DTA_SW + DTA_STRIPES * (y / DTA_BH)];
}

static uint8_t dtaWant(uint32_t x, uint32_t y)
{
    const bool in = x >= (uint32_t)kTake.x && x < (uint32_t)kTake.x + kTake.w &&
                    y >= (uint32_t)kTake.y && y < (uint32_t)kTake.y + kTake.h;
    return !in ? 128u : (dtaAlpha(x, y) & 0x80u) ? 255u : 0u;
}

static bool dtaFail(const char *words)
{
    s_dta.test = 2;
    snprintf(s_dta.words, sizeof(s_dta.words), "%s", words);
    rd__log("date area: off for the run (self-test %s): the DATE snapshot's pass over the whole "
            "target, loaded",
            s_dta.words);
    return false;
}

/* an R8 target cleared whole to 128 (128 / 255: the old form's readback
   below checks the value) */
static void dtaClear(RhiCommandList cl, RhiTexture t, RhiState *st)
{
    rd__transition(cl, t, st, RHI_STATE_RENDER_TARGET);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = t;
    p.color[0].load = RHI_LOAD_CLEAR;
    p.color[0].clear[0] = 128.0f / 255.0f;
    p.color[0].store = RHI_STORE_STORE;
    p.colorCount = 1;
    p.width = DTA_W;
    p.height = DTA_H;
    rhi_cmd_begin_render_pass(cl, &p);
    rhi_cmd_end_render_pass(cl);
}

/* date_snap_ps into t from src over kTake: the old form (area false) or
   the unit's (the sabotage's when sabotage) */
static void dtaSnap(RhiCommandList cl, RhiTexture t, RhiState *st, bool area, bool sabotage,
                    RhiPipeline pipe, const RdPipeKeyInt *k, RdUniform frame, RdUniform draw,
                    RhiBindGroup g)
{
    rd__transition(cl, t, st, RHI_STATE_RENDER_TARGET);
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = t;
    p.color[0].load = RHI_LOAD_LOAD;
    p.colorCount = 1;
    p.width = DTA_W;
    p.height = DTA_H;
    if (area) {
        (void)rd__date_area_form(&p, kTake, sabotage);
    }
    rhi_cmd_begin_render_pass(cl, &p);
    const RhiViewport vp = {0.0f, 0.0f, (float)DTA_W, (float)DTA_H, 0.0f, 1.0f};
    rhi_cmd_set_viewport(cl, &vp);
    rhi_cmd_set_scissor(cl, &kTake);
    rd__set_pipeline(cl, pipe, k);
    rd__bind_uniform(cl, 0, frame);
    rd__bind_uniform(cl, 1, draw);
    rhi_cmd_set_bind_group(cl, 2, g);
    rhi_cmd_draw(cl, 3, 0, 1);
    rhi_cmd_end_render_pass(cl);
    rd__transition(cl, t, st, RHI_STATE_COPY_SRC);
}

static bool dtaRead(RhiTexture t, uint8_t *dst, size_t size, uint32_t *pitch)
{
    if (!rhi_readback_texture(t, RHI_ASPECT_COLOR, dst, size, pitch)) {
        return false;
    }
    return *pitch >= DTA_W && (size_t)*pitch * DTA_H <= size;
}

bool rd__date_area_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !rd__date_area_asked()) {
        return true; /* not asked here: nothing made, nothing to check */
    }
    s_dta.test = 0;
    s_dta.words[0] = '\0';
    if (!vulkan()) {
        return dtaFail("not run: under Vulkan alone");
    }
    if (!g_rd.fs[RD_FS_DATE_SNAP].id || !g_rd.vs[RD_VS_BLIT].id) {
        return dtaFail("not run: date_snap_ps or blit_vs not in this build");
    }
    RdPipeKeyInt k = rd__post_key(RD_VS_BLIT, RD_FS_DATE_SNAP, RHI_FMT_R8_UNORM);
    const RhiPipeline pipe = rd__get_pipeline(&k);
    RhiTexture src = rhi_create_texture(&(RhiTextureDesc){DTA_W, DTA_H, 1, RHI_FMT_RGBA8_UNORM,
                                                          RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED,
                                                          "rd date area source", 0});
    RhiTexture snap[2];
    for (int i = 0; i < 2; i++) {
        snap[i] = rhi_create_texture(
            &(RhiTextureDesc){DTA_W, DTA_H, 1, RHI_FMT_R8_UNORM,
                              RHI_TEX_RENDER_TARGET | RHI_TEX_SAMPLED | RHI_TEX_COPY_SRC,
                              i ? "rd date area snapshot" : "rd date area old snapshot", 0});
    }
    const size_t size = (size_t)(DTA_W + 256u) * DTA_H;
    uint8_t *back[2] = {malloc(size), malloc(size)};
    uint32_t pitch[2] = {0, 0};
    const bool sabotage = rd__date_area_env(NULL) == 2;
    const char *err = NULL;
    if (!pipe.id) {
        err = "not run: date_snap_ps's pipeline could not be made";
    } else if (!src.id || !snap[0].id || !snap[1].id) {
        err = "not run: its textures could not be made";
    } else if (!back[0] || !back[1]) {
        err = "not run: no memory for its readbacks";
    }
    RhiState sSrc = RHI_STATE_UNDEFINED, sSnap[2] = {RHI_STATE_UNDEFINED, RHI_STATE_UNDEFINED};
    if (!err) {
        RhiCommandList cl =
            rd__begin_own_frame(64u * 1024u) ? rhi_begin_commands() : (RhiCommandList){0};
        if (!cl.id) {
            err = "not run: no command list";
        } else {
            rd__transition(cl, src, &sSrc, RHI_STATE_RENDER_TARGET);
            for (uint32_t b = 0; b < DTA_BANDS; b++) {
                for (uint32_t s = 0; s < DTA_STRIPES; s++) {
                    RhiRenderPassDesc p;
                    memset(&p, 0, sizeof(p));
                    p.color[0].texture = src;
                    p.color[0].load = RHI_LOAD_CLEAR;
                    p.color[0].clear[0] = (float)(s * 32u) / 255.0f;
                    p.color[0].clear[1] = (float)(b * 128u) / 255.0f;
                    p.color[0].clear[3] = (float)dtaAlpha(s * DTA_SW, b * DTA_BH) / 255.0f;
                    p.color[0].store = RHI_STORE_STORE;
                    p.colorCount = 1;
                    p.width = DTA_W;
                    p.height = DTA_H;
                    p.area =
                        (RhiRect){(int32_t)(s * DTA_SW), (int32_t)(b * DTA_BH), DTA_SW, DTA_BH};
                    rhi_cmd_begin_render_pass(cl, &p);
                    rhi_cmd_end_render_pass(cl);
                }
            }
            rd__transition(cl, src, &sSrc, RHI_STATE_SHADER_READ);
            IcoDrawCB cb;
            memset(&cb, 0, sizeof(cb));
            cb.uvRect[2] = (float)DTA_W;
            cb.uvRect[3] = (float)DTA_H;
            cb.tex[0] = (float)DTA_W;
            cb.tex[1] = (float)DTA_H;
            cb.tex[2] = 1.0f / (float)DTA_W;
            cb.tex[3] = 1.0f / (float)DTA_H;
            const RdUniform frame = rd__frame_group(DTA_W, DTA_H, 0.0f, 0.0f);
            const RdUniform draw = rd__draw_group(&cb);
            const RhiBindGroup g =
                rd__tex_group(src, rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP,
                                               RD_WRAP_CLAMP));
            if (!frame.group.id || !draw.group.id || !g.id) {
                err = "not run: no bind group";
            } else {
                for (int i = 0; i < 2; i++) {
                    dtaClear(cl, snap[i], &sSnap[i]);
                }
                dtaSnap(cl, snap[0], &sSnap[0], false, false, pipe, &k, frame, draw, g);
                dtaSnap(cl, snap[1], &sSnap[1], true, sabotage, pipe, &k, frame, draw, g);
            }
            rhi_end_commands(cl);
            rhi_submit(cl);
            rhi_wait_idle();
            for (int i = 0; i < 2 && !err; i++) {
                if (rhi_device_lost() || !dtaRead(snap[i], back[i], size, &pitch[i])) {
                    err = rhi_device_lost() ? "not run: the graphics device was lost"
                                            : "not run: a readback failed";
                }
            }
        }
    }
    char words[200];
    words[0] = '\0';
    uint32_t inside = 0;
    for (uint32_t i = 0; i < DTA_W * DTA_H && !err && !words[0]; i++) {
        const uint32_t x = i % DTA_W, y = i / DTA_W;
        const uint8_t want = dtaWant(x, y);
        const uint8_t old = back[0][(size_t)y * pitch[0] + x];
        const uint8_t got = back[1][(size_t)y * pitch[1] + x];
        inside += want != 128u ? 1u : 0u;
        /* no brackets in the words: the tests read them up to the next ')' */
        if (old != want) {
            snprintf(words, sizeof(words), "failed at texel %u, %u %u, the old pass: %u for %u%s",
                     i, x, y, old, want, sabotage ? ", ICO_RD_DATE_AREA=sabotage" : "");
        } else if (got != old) {
            snprintf(words, sizeof(words),
                     "failed at texel %u, %u %u, the pass over its area: %u for the old pass's "
                     "%u%s",
                     i, x, y, got, old, sabotage ? ", ICO_RD_DATE_AREA=sabotage" : "");
        }
    }
    for (int i = 0; i < 2; i++) {
        free(back[i]);
        rd__retire_texture(snap[i]);
    }
    rd__retire_texture(src);
    if (err) {
        return dtaFail(err);
    }
    if (words[0]) {
        return dtaFail(words);
    }
    s_dta.test = 1;
    snprintf(s_dta.words, sizeof(s_dta.words),
             "passed: %u texels of a %ux%u R8 snapshot the same both ways, %u drawn over %ux%u at "
             "%d,%d from %u alpha stripes",
             DTA_W * DTA_H, DTA_W, DTA_H, inside, kTake.w, kTake.h, kTake.x, kTake.y,
             DTA_STRIPES * DTA_BANDS);
    rd__log("date area: on (self-test %s)", s_dta.words);
    return true;
}
