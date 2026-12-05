/* rd_reduce_float_test.c: the reduction's texel function in float
 * (port/shaders/reduce_float.hlsli; port/render/rd_reduce_float.c), CPU only.
 *
 * The float form's statements mirrored in C float (32-bit, floorf: the
 * shader's rf_fold, RF_STEP, rf_modulate, rf_bytes) against the uint form
 * (gs_math.hlsli's gs_fold_ch, gs_fold_applies, gs_tfx_mod, as sprite.hlsl
 * sprite_fold's loop and sprite_straight.hlsl's straight-line entries take
 * them), every result compared:
 *   step      one fold step, every source cs 0..255 x texel cd 0..255 x
 *             factor k 0..128 (the CPU's gate, rd_fades_fold.c) x rounding
 *             {0, 64}: the float step equals gs_fold_ch and stays in 0..255
 *             (so the uint form never wraps), exhaustive
 *   modulate  every texel 0..255 x tint 0..255: rf_modulate equals
 *             gs_tfx_mod, exhaustive
 *   applies   the step's factor ap (step() on the count, the bars-only bit,
 *             the row against the bars' rows) against gs_fold_applies for
 *             every count 0..7 x bars-only mask 0..15 x step 0..3 x rows
 *             around both bar edges of several bar pairs
 *   chain     rf_fold then rf_modulate against sprite_fold's loop then
 *             MODULATE for 2^20 drawn words (texel, tint, the four steps,
 *             meta, alphas, bars, row) plus the edges (k 0, 1, 127, 128;
 *             cs, cd 0 and 255; tint 0, 0x80, 255)
 *   body      rd__reduce_float_body: the identity (TEX, both vertices 0x80)
 *             takes the copy, any other tint the TEX body, the fades case
 *             the fades body, every other case none
 *   env       rd__reduce_float_env's words
 *   fold      the present fold's float body (port/render/rd_fold_float.c,
 *             blit_straight.hlsl blit_fold_float_ps, the same reduce_float.hlsli
 *             statements, so the step, modulate, applies and chain cases
 *             hold it too): its form (MODULATE with TCC: ICO_DF_TEXTURED
 *             and ICO_DF_TCC_RGBA without ICO_DF_DECAL, any other flag
 *             free), its module's name and rd__fold_float_env's words
 * --sabotage: the float step's floor replaced by a rounding to nearest; the
 * program must find the first case that differs (exit 0 when it does, 1
 * when the sabotage goes unseen). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "test/hlsl_shim.h"
#include "gs_math.hlsli"
#include "rd_fold_float.h"
#include "rd_reduce_float.h"
#include "rd_sprite_straight.h" /* RD_SSTR_TEX, RD_SSTR_TEX_FADES */

static int s_fail;
static int s_sabotage;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            if (s_fail < 8) {                                                                      \
                printf("FAIL %s:%d: ", __FILE__, __LINE__);                                        \
                printf(__VA_ARGS__);                                                               \
                printf("\n");                                                                      \
            }                                                                                      \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

static float rfFloor(float x)
{
    return s_sabotage ? floorf(x + 0.5f) : floorf(x);
}

static float stepf(float edge, float x)
{
    return x >= edge ? 1.0f : 0.0f; /* HLSL step(edge, x) */
}

static float maxf(float a, float b)
{
    return a > b ? a : b;
}

static float rfCh(uint32_t s, uint32_t ch)
{
    return (float)((s >> (8u * ch)) & 255u);
}

/* RF_STEP(K, S) on t (reduce_float.hlsli) */
static void rfStep(float t[4], uint32_t k, uint32_t s, uint32_t meta, uint32_t alphas, float n,
                   float rr, float bar)
{
    const float kk = (float)(s >> 24);
    const float band = (float)((meta >> (4u + k)) & 1u);
    const float ap = stepf((float)k + 0.5f, n) * maxf(1.0f - band, bar);
    for (uint32_t ch = 0; ch < 3u; ch++) {
        const float a = rfCh(s, ch) * kk + rr;
        t[ch] += rfFloor((a - t[ch] * kk) * (ap * (1.0f / 128.0f)));
    }
    t[3] += ap * ((float)((alphas >> (8u * k)) & 255u) - t[3]);
}

/* rf_fold (reduce_float.hlsli) */
static void rfFold(float t[4], float y, const uint32_t steps[4], uint32_t meta, uint32_t alphas,
                   uint32_t bars)
{
    const float rr = (float)((meta >> 3) & 1u) * 64.0f;
    const float n = (float)(meta & 7u);
    const float lo = (float)(bars & 0xFFFFu), hi = (float)(bars >> 16);
    const float bar = maxf(stepf(y + 1.0f, lo), stepf(hi, y));
    for (uint32_t k = 0; k < 4u; k++) {
        rfStep(t, k, steps[k], meta, alphas, n, rr, bar);
    }
}

/* rf_modulate */
static float rfModulate(float t, float c)
{
    const float m = rfFloor(t * c * (1.0f / 128.0f));
    return m < 255.0f ? m : 255.0f;
}

/* sprite_fold's loop on row y, then MODULATE with TCC (the uint form) */
static void uintG(const uint32_t t0[4], int y, const uint32_t steps[4], uint32_t meta,
                  uint32_t alphas, uint32_t bars, const uint32_t tint[4], uint32_t out[4])
{
    uint32_t t[4] = {t0[0], t0[1], t0[2], t0[3]};
    const int r = (meta & 8u) != 0u ? 64 : 0;
    for (uint32_t i = 0; i < (meta & 7u) && i < 4u; i++) {
        if (gs_fold_applies(i, meta, bars, y)) {
            const uint32_t s = steps[i];
            const uint32_t n[4] = {gs_fold_ch(s, 0u, t[0], r), gs_fold_ch(s, 1u, t[1], r),
                                   gs_fold_ch(s, 2u, t[2], r), (alphas >> (8u * i)) & 255u};
            memcpy(t, n, sizeof(t));
        }
    }
    for (int ch = 0; ch < 4; ch++) {
        out[ch] = gs_tfx_mod(t[ch], tint[ch]);
    }
}

static uint32_t s_rng = 0x1234567u;

static uint32_t rnd(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

static void testStep(void)
{
    uint64_t n = 0;
    for (int r = 0; r <= 64; r += 64) {
        for (uint32_t k = 0; k <= 128u; k++) {
            for (uint32_t cs = 0; cs < 256u; cs++) {
                const uint32_t s = cs | (k << 24);
                const float kk = (float)k, a = (float)cs * kk + (float)r;
                for (uint32_t cd = 0; cd < 256u; cd++) {
                    const uint32_t want = gs_fold_ch(s, 0u, cd, r);
                    const float t = (float)cd;
                    const float got = t + rfFloor((a - t * kk) * (1.0f / 128.0f));
                    CHECK(got == (float)want && want <= 255u,
                          "step cs %u cd %u k %u r %d: float %.1f, uint %u", cs, cd, k, r,
                          (double)got, want);
                    n++;
                }
            }
        }
    }
    printf("step: %llu cases\n", (unsigned long long)n);
}

static void testModulate(void)
{
    for (uint32_t t = 0; t < 256u; t++) {
        for (uint32_t c = 0; c < 256u; c++) {
            const float got = rfModulate((float)t, (float)c);
            CHECK(got == (float)gs_tfx_mod(t, c), "modulate t %u c %u: float %.1f, uint %u", t, c,
                  (double)got, gs_tfx_mod(t, c));
        }
    }
    printf("modulate: 65536 cases\n");
}

static void testApplies(void)
{
    static const uint32_t kBars[4][2] = {{0, 0}, {3, 445}, {100, 101}, {200, 100}};
    uint64_t n = 0;
    for (uint32_t count = 0; count < 8u; count++) {
        for (uint32_t band = 0; band < 16u; band++) {
            const uint32_t meta = count | (band << 4);
            for (int b = 0; b < 4; b++) {
                const uint32_t bars = kBars[b][0] | (kBars[b][1] << 16);
                for (int y = 0; y < 460; y++) {
                    const float lo = (float)kBars[b][0], hi = (float)kBars[b][1];
                    const float bar = maxf(stepf((float)y + 1.0f, lo), stepf(hi, (float)y));
                    for (uint32_t k = 0; k < 4u; k++) {
                        const float bd = (float)((meta >> (4u + k)) & 1u);
                        const float ap =
                            stepf((float)k + 0.5f, (float)count) * maxf(1.0f - bd, bar);
                        const bool want = gs_fold_applies(k, meta, bars, y);
                        CHECK(ap == (want ? 1.0f : 0.0f),
                              "applies k %u meta 0x%x bars 0x%x y %d: %.1f for %d", k, meta, bars,
                              y, (double)ap, (int)want);
                        n++;
                    }
                }
            }
        }
    }
    printf("applies: %llu cases\n", (unsigned long long)n);
}

static uint32_t edgeByte(uint32_t r)
{
    static const uint32_t e[6] = {0u, 1u, 127u, 128u, 254u, 255u};
    return (r & 1u) ? e[(r >> 1) % 6u] : (r >> 8) & 255u;
}

static void testChain(void)
{
    const uint32_t kN = 1u << 20;
    for (uint32_t i = 0; i < kN; i++) {
        const bool edges = (i & 7u) == 0u;
        uint32_t t0[4], tint[4], steps[4];
        for (int ch = 0; ch < 4; ch++) {
            t0[ch] = edges ? edgeByte(rnd()) : rnd() & 255u;
            tint[ch] = edges ? edgeByte(rnd()) : rnd() & 255u;
        }
        for (int k = 0; k < 4; k++) {
            uint32_t kk = rnd() % 129u;
            if (edges) {
                static const uint32_t ke[4] = {0u, 1u, 127u, 128u};
                kk = ke[rnd() & 3u];
            }
            const uint32_t rgb =
                edges ? (edgeByte(rnd()) | (edgeByte(rnd()) << 8) | (edgeByte(rnd()) << 16))
                      : rnd() & 0xFFFFFFu;
            steps[k] = rgb | (kk << 24);
        }
        const uint32_t meta = (rnd() % 5u) | (rnd() & 8u) | (rnd() & 0xF0u);
        const uint32_t alphas = rnd();
        const uint32_t lo = rnd() % 64u, hi = 384u + rnd() % 64u;
        const uint32_t bars = lo | (hi << 16);
        const int y = (int)(rnd() % 448u);
        uint32_t want[4];
        uintG(t0, y, steps, meta, alphas, bars, tint, want);
        float t[4] = {(float)t0[0], (float)t0[1], (float)t0[2], (float)t0[3]};
        rfFold(t, (float)y, steps, meta, alphas, bars);
        for (int ch = 0; ch < 4; ch++) {
            const float got = rfModulate(t[ch], (float)tint[ch]);
            CHECK(got == (float)want[ch],
                  "chain %u ch %d: float %.1f, uint %u (meta 0x%x, row %d, bars 0x%x)", i, ch,
                  (double)got, want[ch], meta, y, bars);
        }
    }
    printf("chain: %u cases\n", kN);
}

static void testBody(void)
{
    const uint8_t id[4] = {0x80, 0x80, 0x80, 0x80};
    const uint8_t off[4] = {0x80, 0x80, 0x7F, 0x80};
    const uint8_t a[4] = {0x80, 0x80, 0x80, 0x81};
    CHECK(rd__reduce_float_body(RD_SSTR_TEX, id, id) == RD_FS_RFL_COPY, "the identity's copy");
    CHECK(rd__reduce_float_body(RD_SSTR_TEX, id, off) == RD_FS_RFL_TEX, "the second vertex tinted");
    CHECK(rd__reduce_float_body(RD_SSTR_TEX, a, id) == RD_FS_RFL_TEX, "the first's alpha 0x81");
    CHECK(rd__reduce_float_body(RD_SSTR_TEX_FADES, id, id) == RD_FS_RFL_FADES,
          "the fades case at 0x80: the fades body (one step at least)");
    CHECK(rd__reduce_float_body(RD_SSTR_TEX_FIX, id, id) == -1, "the FIX case: none");
    CHECK(rd__reduce_float_body(-1, id, id) == -1, "no case: none");
    CHECK(rd__reduce_float_fs_name(RD_FS_RFL_FADES) != NULL &&
              strcmp(rd__reduce_float_fs_name(RD_FS_RFL_FADES), "reduce_float_fades_ps") == 0,
          "the fades slot's module");
    CHECK(rd__reduce_float_fs_name(RD_FS_SPRITE) == NULL, "sprite_ps's slot not ours");
}

static void testEnv(void)
{
    CHECK(rd__reduce_float_env("") == -1, "empty: unset");
    CHECK(rd__reduce_float_env("0") == 0, "0");
    CHECK(rd__reduce_float_env("1") == 1, "1");
    CHECK(rd__reduce_float_env("sabotage") == 2, "sabotage");
}

static void testFold(void)
{
    const uint32_t t = (uint32_t)ICO_DF_TEXTURED, c = (uint32_t)ICO_DF_TCC_RGBA;
    const uint32_t d = (uint32_t)ICO_DF_DECAL, f = (uint32_t)ICO_DF_FOLD;
    CHECK(rd__fold_float_form(t | c), "MODULATE with TCC");
    CHECK(rd__fold_float_form(t | c | f), "with the fades fold");
    CHECK(!rd__fold_float_form(t), "TCC RGB: blit_fold_ps");
    CHECK(!rd__fold_float_form(t | c | d), "DECAL: blit_fold_ps");
    CHECK(!rd__fold_float_form(c), "not textured: blit_fold_ps");
    CHECK(!rd__fold_float_form(0u), "no flag: blit_fold_ps");
    CHECK(rd__fold_float_fs_name(RD_FS_BLIT_FOLD_FLOAT) != NULL &&
              strcmp(rd__fold_float_fs_name(RD_FS_BLIT_FOLD_FLOAT), "blit_fold_float_ps") == 0,
          "the fold's float slot's module");
    CHECK(rd__fold_float_fs_name(RD_FS_BLIT_FOLD) == NULL, "blit_fold_ps's slot not ours");
    CHECK(rd__reduce_float_fs_name(RD_FS_BLIT_FOLD_FLOAT) != NULL,
          "named through rd__reduce_float_fs_name (the pipelines' chain)");
    CHECK(rd__fold_float_env("") == -1, "fold: empty: unset");
    CHECK(rd__fold_float_env("0") == 0, "fold: 0");
    CHECK(rd__fold_float_env("1") == 1, "fold: 1");
    CHECK(rd__fold_float_env("sabotage") == 2, "fold: sabotage");
}

int main(int argc, char **argv)
{
    s_sabotage = argc > 1 && strcmp(argv[1], "--sabotage") == 0;
    if (s_sabotage) {
        testStep();
        if (s_fail == 0) {
            printf("rd_reduce_float_test --sabotage: FAIL: the rounding to nearest went unseen\n");
            return 1;
        }
        printf("rd_reduce_float_test --sabotage: ok (%d cases differ, as they must)\n", s_fail);
        return 0;
    }
    testStep();
    testModulate();
    testApplies();
    testChain();
    testBody();
    testEnv();
    testFold();
    if (s_fail) {
        printf("rd_reduce_float_test: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_reduce_float_test: ok\n");
    return 0;
}
