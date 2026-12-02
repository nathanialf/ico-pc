/* rd_mblur_axis_test.c: the motion blur's axis table, its pure parts, no
 * device (port/render/rd_mblur_axis.c, rd_mblur_axis.h;
 * port/shaders/mblur_axis.hlsl).
 *
 *   rd_mblur_axis_test
 *
 *   t1  ICO_RD_MBLUR_AXIS's words: unset, 0, 1, sabotage; every reason has
 *       its words; the slot's name
 *   t2  rd__mblur_axis_c against fx_mblur_ps's statements written in C
 *       floats (the GPU's correctly rounded steps), at every texel of the
 *       Pixel 4 XL's play (3040 x 1440 at 3.75 x 3.214 with the Full pixel
 *       crop of 10 texels, and without it), its title (5.9375 x 2.8125), the
 *       self-test's cases (3060 x 1440 for 816 x 448, 2x), 3042 x 1440 for
 *       816 x 448 (some columns within the margin: refused) and 40 random
 *       geometries: where it proves a value, that value; at the phone's and
 *       the self-test's geometries, every texel proven
 *   t3  the margin: the same model with the divide moved one and two ulps
 *       either way and the add and the product rounded the other way gives
 *       the proven value at every proven texel of t2's geometries
 *   t4  rd__mblur_axis_crop16: the phone's crop (10 of 3040: 160), 0, a
 *       half refused
 *   t5  refusals: a scale of 0, an empty rect, a division outside its proof
 *   t6  rd__mblur_axis_table at the phone's play: the inside 3038 x 1438 at
 *       1,1 all proven, the bytes low and high of each value, 0 outside;
 *       shiftX moves row 0 by 16; an inside past 4096 refused (SIZE)
 *   t7  the shader's text: no branch keyword in the entry */
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fx_straight.h"
#include "rd_mblur_axis.h"
#include "shader_consts.h"

static int failures;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* fx_mblur_ps's statements for one axis (fx_straight.hlsl fxs_gs_pos,
 * fxs_uv) in C floats; ulps moves the divide's result by that many ulps,
 * other rounds the add and the product toward the other neighbour */
static int32_t modelC(const RdMbaAxis *a, uint32_t p, int ulps, int other)
{
    const float fp = ((float)p + 0.5f) + a->vpo;
    float fc = fp / a->ts;
    for (int k = 0; k < (ulps < 0 ? -ulps : ulps); k++) {
        fc = nextafterf(fc, ulps < 0 ? -FLT_MAX : FLT_MAX);
    }
    float t = (fc - 0.5f) * 16.0f;
    float g = t + 0.5f;
    if (other) {
        g = nextafterf(g, (double)t + 0.5 > (double)g ? FLT_MAX : -FLT_MAX);
    }
    const int32_t gp = (int32_t)floorf(g);
    const int32_t ox = (int32_t)nearbyintf(a->origin * 16.0f);
    const int32_t X = ox + gp;
    const int64_t n = (int64_t)(X - a->p0) * (int64_t)(a->t1 - a->t0);
    const int32_t u = a->t0 + (int32_t)(n / (int64_t)(a->p1 - a->p0));
    float prod = (float)u * a->s;
    if (other) {
        const double exact = (double)u * (double)a->s;
        if ((double)prod != exact) {
            prod = nextafterf(prod, exact > (double)prod ? FLT_MAX : -FLT_MAX);
        }
    }
    return (int32_t)nearbyintf(prod) - a->crop16 - 8;
}

typedef struct Geo {
    const char *name;
    uint32_t w, h;   /* the target's texels */
    uint32_t gw, gh; /* the GS frame */
    float sx, sy;    /* the target's scale */
    float vpo;       /* the Full pixel crop's texels (vpo.z) */
    float ssx, ssy;  /* the source's scale */
    int32_t crop16;
    bool all; /* every texel must be proven */
} Geo;

static void axesOf(const Geo *g, RdMbaAxis *x, RdMbaAxis *y)
{
    const int32_t ox = 2048 - (int32_t)(g->gw / 2u), oy = 2048 - (int32_t)(g->gh / 2u);
    *x = (RdMbaAxis){(float)ox,
                     g->sx,
                     g->vpo,
                     16 * ox - 4,
                     16 * ox - 4 + 16 * (int32_t)g->gw,
                     4,
                     4 + 16 * (int32_t)g->gw,
                     g->ssx,
                     g->crop16};
    *y = (RdMbaAxis){(float)oy,
                     g->sy,
                     0.0f,
                     16 * oy - 4,
                     16 * oy - 4 + 16 * (int32_t)g->gh,
                     4,
                     4 + 16 * (int32_t)(g->gh / 2u),
                     g->ssy,
                     0};
}

static uint32_t rng(uint32_t *s)
{
    *s = *s * 1664525u + 1013904223u;
    return *s >> 8;
}

static void checkGeo(const Geo *g, uint64_t *proven, uint64_t *seen)
{
    RdMbaAxis ax[2];
    axesOf(g, &ax[0], &ax[1]);
    for (int k = 0; k < 2; k++) {
        const uint32_t n = k ? g->h : g->w;
        uint32_t bad = 0, refused = 0;
        for (uint32_t p = 0; p < n; p++) {
            int32_t c = 0;
            (*seen)++;
            if (!rd__mblur_axis_c(&ax[k], p, &c)) {
                refused++;
                continue;
            }
            (*proven)++;
            const int32_t want = modelC(&ax[k], p, 0, 0);
            if (c != want && bad++ < 3) {
                CHECK(0, "%s %s %u: %d for the model's %d", g->name, k ? "row" : "column", p, c,
                      want);
            }
            /* t3: the GPU's allowed roundings give the same value */
            for (int u = -2; u <= 2; u++) {
                for (int o = 0; o < 2; o++) {
                    const int32_t m = modelC(&ax[k], p, u, o);
                    if (m != c && bad++ < 3) {
                        CHECK(0, "%s %s %u: %d proven, %d with the divide %d ulps on, other %d",
                              g->name, k ? "row" : "column", p, c, m, u, o);
                    }
                }
            }
        }
        if (g->all) {
            CHECK(refused == 0, "%s: %u %ss not proven", g->name, refused, k ? "row" : "column");
        }
    }
}

static char *readText(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *t = n > 0 ? malloc((size_t)n + 1u) : NULL;
    if (t && fread(t, 1, (size_t)n, f) != (size_t)n) {
        free(t);
        t = NULL;
    }
    if (t) {
        t[n] = '\0';
    }
    fclose(f);
    return t;
}

int main(void)
{
    /* t1 */
    CHECK(rd__mblur_axis_env("") == -1, "empty");
    CHECK(rd__mblur_axis_env("0") == 0, "0");
    CHECK(rd__mblur_axis_env("1") == 1, "1");
    CHECK(rd__mblur_axis_env("sabotage") == 2, "sabotage");
    for (int w = 0; w < RD_MBA_WHY_COUNT; w++) {
        CHECK(rd__mblur_axis_why_text(w) && strcmp(rd__mblur_axis_why_text(w), "?") != 0 &&
                  rd__mblur_axis_why_text(w)[0],
              "reason %d", w);
    }
    CHECK(strcmp(rd__mblur_axis_fs_name(RD_FS_MBLUR_AXIS), RD_MBA_NAME) == 0, "the slot's name");
    CHECK(rd__mblur_axis_fs_name(RD_FS_PL_MBLUR) == NULL, "not its slot");

    /* t2, t3 */
    const Geo fixed[] = {
        {"play", 3040, 1440, 816, 448, 3.75f, 1440.0f / 448.0f, 10.0f, 3.75f, 1440.0f / 224.0f, 160,
         true},
        {"play uncropped", 3040, 1440, 816, 448, 3.75f, 1440.0f / 448.0f, 0.0f, 3.75f,
         1440.0f / 224.0f, 0, true},
        {"title", 3040, 1440, 512, 512, 5.9375f, 2.8125f, 0.0f, 5.9375f, 1440.0f / 256.0f, 0, true},
        {"self-test play", 3060, 1440, 816, 448, 3.75f, 1440.0f / 448.0f, 0.0f, 3.75f,
         1440.0f / 224.0f, 0, true},
        {"self-test 2x", 192, 112, 96, 56, 2.0f, 2.0f, 0.0f, 2.0f, 2.0f, 0, true},
        {"3042", 3042, 1440, 816, 448, 3042.0f / 816.0f, 1440.0f / 448.0f, 0.0f, 3042.0f / 816.0f,
         1440.0f / 224.0f, 0, false},
    };
    uint64_t proven = 0, seen = 0;
    for (size_t i = 0; i < sizeof(fixed) / sizeof(fixed[0]); i++) {
        checkGeo(&fixed[i], &proven, &seen);
    }
    uint32_t s = 12345u;
    for (int i = 0; i < 40; i++) {
        Geo g;
        memset(&g, 0, sizeof(g));
        g.name = "random";
        g.gw = 96u + rng(&s) % 800u;
        g.gh = 64u + rng(&s) % 480u;
        g.gh &= ~1u;
        g.sx = 1.0f + (float)(rng(&s) % 5000u) / 1000.0f;
        g.sy = 1.0f + (float)(rng(&s) % 5000u) / 1000.0f;
        g.w = (uint32_t)((float)g.gw * g.sx);
        g.h = (uint32_t)((float)g.gh * g.sy);
        g.w = g.w > 4000u ? 4000u : g.w;
        g.h = g.h > 4000u ? 4000u : g.h;
        g.ssx = g.sx * (rng(&s) % 2u ? 1.0f : 0.5f);
        g.ssy = 2.0f * g.sy;
        g.vpo = (float)(rng(&s) % 21u);
        g.crop16 = (int32_t)(rng(&s) % 5u) * 16;
        checkGeo(&g, &proven, &seen);
    }
    printf("t2: %llu of %llu texels proven\n", (unsigned long long)proven,
           (unsigned long long)seen);
    CHECK(proven * 10u > seen * 9u, "too few proven: %llu of %llu", (unsigned long long)proven,
          (unsigned long long)seen);

    /* t4 */
    int32_t crop = -1;
    CHECK(rd__mblur_axis_crop16(10.0f / 3040.0f, 3040.0f, &crop) && crop == 160, "crop %d", crop);
    CHECK(rd__mblur_axis_crop16(0.0f, 3040.0f, &crop) && crop == 0, "no crop %d", crop);
    CHECK(!rd__mblur_axis_crop16(0.5f / 16.0f, 1.0f, &crop), "a half refused");

    /* t5 */
    RdMbaAxis a, b;
    axesOf(&fixed[0], &a, &b);
    int32_t c = 0;
    RdMbaAxis z = a;
    z.ts = 0.0f;
    CHECK(!rd__mblur_axis_c(&z, 100u, &c), "scale 0");
    z = a;
    z.p1 = z.p0;
    CHECK(!rd__mblur_axis_c(&z, 100u, &c), "an empty rect");
    z = a;
    z.t1 = z.t0 + 2000000;
    z.p1 = z.p0 + 1;
    CHECK(!rd__mblur_axis_c(&z, 100u, &c), "a quotient past the proof");

    /* t6 */
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.param[0] = (float)(16 * 1640 - 4);
    cb.param[1] = (float)(16 * 1824 - 4);
    cb.param[2] = cb.param[0] + 16.0f * 816.0f;
    cb.param[3] = cb.param[1] + 16.0f * 448.0f;
    cb.uvRect[0] = 4.0f;
    cb.uvRect[1] = 4.0f;
    cb.uvRect[2] = 4.0f + 16.0f * 816.0f;
    cb.uvRect[3] = 4.0f + 16.0f * 224.0f;
    cb.scale[0] = 3.75f;
    cb.scale[1] = 1440.0f / 224.0f;
    cb.scale[2] = 10.0f / 3040.0f;
    cb.tex[2] = 3040.0f;
    cb.tex[3] = 1440.0f;
    const RdFxsView v = {1640.0f, 1824.0f, 3.75f, 1440.0f / 448.0f, 10.0f};
    uint8_t *t = malloc((size_t)RD_MBA_W * 2u * 4u);
    uint8_t *t2 = malloc((size_t)RD_MBA_W * 2u * 4u);
    int axis = -1;
    int32_t at = -1;
    const RhiRect in = {1, 1, 3038, 1438};
    CHECK(t && t2, "memory");
    if (t && t2) {
        CHECK(rd__mblur_axis_table(&cb, &v, in, 0, t, &axis, &at) == RD_MBA_WHY_NONE,
              "the phone's play refused (axis %d at %d)", axis, at);
        RdMbaAxis x, y;
        CHECK(rd__mblur_axis_axes(&cb, &v, &x, &y), "axes");
        uint32_t bad = 0;
        for (uint32_t p = 0; p < RD_MBA_W; p++) {
            for (int k = 0; k < 2; k++) {
                const uint8_t *e = t + ((size_t)k * RD_MBA_W + p) * 4u;
                const uint32_t lo = k ? (uint32_t)in.y : (uint32_t)in.x;
                const uint32_t n = k ? in.h : in.w;
                const int32_t got = e[0] + 256 * e[1];
                const int32_t want = p >= lo && p < lo + n ? modelC(k ? &y : &x, p, 0, 0) : 0;
                if ((got != want || e[2] || e[3]) && bad++ < 3) {
                    CHECK(0, "table %s %u: %d for %d", k ? "row" : "column", p, got, want);
                }
            }
        }
        CHECK(rd__mblur_axis_table(&cb, &v, in, 16, t2, &axis, &at) == RD_MBA_WHY_NONE, "shift");
        for (uint32_t p = (uint32_t)in.x; p < (uint32_t)in.x + in.w; p++) {
            const int32_t c0 = t[p * 4u] + 256 * t[p * 4u + 1u];
            const int32_t c1 = t2[p * 4u] + 256 * t2[p * 4u + 1u];
            if (c1 != c0 + 16 && bad++ < 6) {
                CHECK(0, "shift at column %u: %d for %d", p, c1, c0 + 16);
            }
        }
        CHECK(memcmp(t + RD_MBA_W * 4u, t2 + RD_MBA_W * 4u, RD_MBA_W * 4u) == 0, "rows unshifted");
        const RhiRect wide = {100, 1, 4000, 10};
        CHECK(rd__mblur_axis_table(&cb, &v, wide, 0, t2, &axis, &at) == RD_MBA_WHY_SIZE &&
                  axis == 0,
              "past 4096");
    }
    free(t);
    free(t2);

    /* t7 */
    char *src = readText(ICO_SHADER_SRC_DIR "/mblur_axis.hlsl");
    CHECK(src != NULL, "mblur_axis.hlsl not read");
    if (src) {
        const char *body = strstr(src, "fx_mblur_axis_ps(float4 pos");
        CHECK(body != NULL, "the entry");
        if (body) {
            CHECK(!strstr(body, "if (") && !strstr(body, "for (") && !strstr(body, "while") &&
                      !strstr(body, "discard") && !strstr(body, " ? "),
                  "a branch keyword in the entry");
        }
        free(src);
    }

    if (failures) {
        printf("rd_mblur_axis_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_mblur_axis_test: ok\n");
    return 0;
}
