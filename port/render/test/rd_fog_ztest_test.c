/* rd_fog_ztest_test.c: the fog's Z test by the depth test, its pure parts
 * and a C mirror of the depth test against fog_straight_ps's discard, no
 * device (port/render/rd_fog_ztest.c, rd_fog_ztest.h;
 * port/shaders/fog_straight.hlsl FOG_ZTEST).
 *
 *   rd_fog_ztest_test
 *
 *   t1  ICO_RD_FOG_ZTEST's words: unset, 0, 1, sabotage
 *   t2  rd__fog_zt_why: fog_straight_ps's key in the early form (D32F_S8
 *       bound, ALWAYS, no write, no stencil, one sample), held or here,
 *       with the two-pass build's bit, taken; the fog in its own pass
 *       (RD_FE_NONE) refused as not bound; another entry, no depth bound,
 *       the test or write of another draw, a stencil, MSAA, a destination
 *       read, a Z test not GEQUAL refused as the key
 *   t3  rd__fog_zt_twin: the slot fog_straight_zt_ps's, the test GEQUAL
 *       (GREATER sabotaged), every other field of the key unchanged
 *   t4  the mirror: the sprite's depth as the vertex shader writes it
 *       (gs_depth: gs_z_to_depth of its Z at the FrameCB's scale) against
 *       the stored depth by the depth test GEQUAL, and fog_straight_ps's
 *       ds >= d with its Z bound, over depths across the float range, the
 *       top band and sprite Zs past 0xFFFF0000: the same verdict and the
 *       same Z everywhere; GREATER (the sabotage) apart at the equal depth
 *   t5  the shader's text: the FOG_ZTEST build holds no discard and keeps
 *       z = min(z, zs); its two builds registered with FOG_ZTEST=1
 *   t6  the 10 s line's words and the entry's name; without a device and
 *       not asked (the default) the turn leaves the draw as it is,
 *       uncounted, and the start-up set gains no key of it; asked (the
 *       bench's row on) the turn leaves the draw as it is and counts it
 *       seen, kept for its self-test
 *   t7  the default off in every build: RD_FOG_ZTEST_DEFAULT 0, and the
 *       start's state line (rd__fog_zt_init with ICO_RD_FOG_ZTEST unset,
 *       stderr into the log named by argv[1]) says off by the build's
 *       default with its self-test not run */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_fog_early.h" /* RD_FE_NONE, RD_FE_HELD, RD_FE_HERE */
#include "rd_fog_ztest.h"
#include "rd_nodiscard.h" /* RD_NODUAL_ON */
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

#define ZSCALE_32F (1.0f / 8589934592.0f)

/* gs_math.hlsli gs_z_to_depth (the float depth's case): the sprite's depth
   from its vertex shader (common.hlsli gs_depth, precise) */
static float zToDepth(uint32_t z, float scale)
{
    if (z >= 0xFFFF0000u) {
        return (1.0f - 1.0f / 256.0f) + (float)(z - 0xFFFF0000u) * (1.0f / 16777216.0f);
    }
    return (float)z * scale;
}

/* the Z both entries read the table at (fog_straight.hlsl's selects) */
static uint32_t zOf(float d, float scale)
{
    const float band = 1.0f - 1.0f / 256.0f;
    const uint32_t zTop = 0xFFFF0000u + (uint32_t)(fmaxf(d - band, 0.0f) * 16777216.0f);
    const uint32_t zLin = (uint32_t)fminf(fmaxf(d / scale, 0.0f), 4294967040.0f);
    return d >= band ? zTop : zLin;
}

/* fog_straight_ps: false where it discards */
static bool straightZ(float d, uint32_t spriteZ, float scale, uint32_t *z)
{
    const float band = 1.0f - 1.0f / 256.0f;
    const float dsTop = band + (float)(spriteZ - 0xFFFF0000u) * (1.0f / 16777216.0f);
    const float ds = spriteZ >= 0xFFFF0000u ? dsTop : (float)spriteZ * scale;
    if (!(ds >= d)) {
        return false;
    }
    const uint32_t zz = zOf(d, scale);
    *z = zz < spriteZ ? zz : spriteZ;
    return true;
}

/* the depth test (fragment depth GEQUAL stored, or GREATER), then
   fog_straight_zt_ps: false where the test rejects the fragment */
static bool ztestZ(float d, uint32_t spriteZ, float scale, bool greater, uint32_t *z)
{
    const float frag = zToDepth(spriteZ, scale);
    if (!(greater ? frag > d : frag >= d)) {
        return false;
    }
    const uint32_t zz = zOf(d, scale);
    *z = zz < spriteZ ? zz : spriteZ;
    return true;
}

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = n > 0 ? (char *)malloc((size_t)n + 1u) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) {
        free(b);
        b = NULL;
    }
    fclose(f);
    if (b) {
        b[n] = '\0';
    }
    return b;
}

/* fog_straight_ps's key as doFog holds it in the early form, and the
   game's fog's DrawCB (ZFog.c) */
static void earlyFog(RdPipeKeyInt *k, IcoDrawCB *cb)
{
    memset(k, 0, sizeof(*k));
    k->fs = RD_FS_FOG_STRAIGHT;
    k->depthFmt = RHI_FMT_D32F_S8;
    k->gs.ztst = RD_ZTST_ALWAYS;
    k->gs.zwrite = RD_ZWRITE_OFF;
    k->gs.stencil = RD_STENCIL_OFF;
    k->dst = RHI_DST_READ_NONE;
    memset(cb, 0, sizeof(*cb));
    cb->mode[0] = (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA;
    cb->col[0] = 0xFFFFFFu;
    cb->col[1] = RD_ZTST_GEQUAL;
    cb->param[0] = ZSCALE_32F;
    cb->param[3] = 1.0f;
}

int main(int argc, char **argv)
{
    /* t1 */
    CHECK(rd__fog_zt_env("") == -1, "empty");
    CHECK(rd__fog_zt_env("0") == 0, "0");
    CHECK(rd__fog_zt_env("1") == 1, "1");
    CHECK(rd__fog_zt_env("sabotage") == 2, "sabotage");

    /* t2 */
    RdPipeKeyInt k;
    IcoDrawCB cb;
    earlyFog(&k, &cb);
    CHECK(rd__fog_zt_why(&k, &cb, RD_FE_HELD) == RD_FZT_WHY_NONE, "held");
    CHECK(rd__fog_zt_why(&k, &cb, RD_FE_HERE) == RD_FZT_WHY_NONE, "here");
    CHECK(rd__fog_zt_why(&k, &cb, RD_FE_NONE) == RD_FZT_WHY_BOUND, "the fog's own pass");
    k.gs.nodual = RD_NODUAL_ON;
    CHECK(rd__fog_zt_why(&k, &cb, RD_FE_HERE) == RD_FZT_WHY_NONE, "the two-pass build");
    earlyFog(&k, &cb);
    k.fs = RD_FS_FOG;
    CHECK(rd__fog_zt_why(&k, &cb, RD_FE_HERE) == RD_FZT_WHY_KEY, "fog_lut_ps's key");
    earlyFog(&k, &cb);
    k.fs = RD_FS_FOG_LOCAL;
    CHECK(rd__fog_zt_why(&k, &cb, RD_FE_HERE) == RD_FZT_WHY_KEY, "the local read's key");
    earlyFog(&k, &cb);
    k.depthFmt = RHI_FMT_UNKNOWN;
    CHECK(rd__fog_zt_why(&k, &cb, RD_FE_HERE) == RD_FZT_WHY_KEY, "no depth bound");
    earlyFog(&k, &cb);
    k.gs.ztst = RD_ZTST_GEQUAL;
    CHECK(rd__fog_zt_why(&k, &cb, RD_FE_HERE) == RD_FZT_WHY_KEY, "a test in the key");
    earlyFog(&k, &cb);
    k.gs.zwrite = RD_ZWRITE_ON;
    CHECK(rd__fog_zt_why(&k, &cb, RD_FE_HERE) == RD_FZT_WHY_KEY, "a depth write");
    earlyFog(&k, &cb);
    k.gs.stencil = 1;
    CHECK(rd__fog_zt_why(&k, &cb, RD_FE_HERE) == RD_FZT_WHY_KEY, "a stencil");
    earlyFog(&k, &cb);
    k.gs.msaa = 4;
    CHECK(rd__fog_zt_why(&k, &cb, RD_FE_HERE) == RD_FZT_WHY_KEY, "MSAA");
    earlyFog(&k, &cb);
    k.dst = (uint8_t)(RHI_DST_READ_NONE + 1);
    CHECK(rd__fog_zt_why(&k, &cb, RD_FE_HERE) == RD_FZT_WHY_KEY, "a destination read");
    earlyFog(&k, &cb);
    cb.col[1] = RD_ZTST_GREATER;
    CHECK(rd__fog_zt_why(&k, &cb, RD_FE_HERE) == RD_FZT_WHY_KEY, "Z GREATER");
    cb.col[1] = RD_ZTST_ALWAYS;
    CHECK(rd__fog_zt_why(&k, &cb, RD_FE_HERE) == RD_FZT_WHY_KEY, "Z ALWAYS");
    for (int w = 0; w < RD_FZT_WHY_COUNT; w++) {
        CHECK(strcmp(rd__fog_zt_why_text(w), "?") != 0 && rd__fog_zt_why_text(w)[0],
              "reason %d has words", w);
    }
    CHECK(strcmp(rd__fog_zt_why_text(RD_FZT_WHY_COUNT), "?") == 0, "no reason past");

    /* t3 */
    earlyFog(&k, &cb);
    k.gs.nodual = RD_NODUAL_ON;
    k.colorFmt = RHI_FMT_RGBA8_UNORM;
    RdPipeKeyInt t = rd__fog_zt_twin(&k, false);
    CHECK(t.fs == RD_FS_FOG_ZTEST && t.gs.ztst == RD_ZTST_GEQUAL, "the twin: slot %u test %u",
          (unsigned)t.fs, (unsigned)t.gs.ztst);
    RdPipeKeyInt back = t;
    back.fs = k.fs;
    back.gs.ztst = k.gs.ztst;
    CHECK(memcmp(&back, &k, sizeof(k)) == 0, "the twin's other fields changed");
    t = rd__fog_zt_twin(&k, true);
    CHECK(t.fs == RD_FS_FOG_ZTEST && t.gs.ztst == RD_ZTST_GREATER, "the sabotaged twin");
    CHECK(RD_FS_FOG_ZTEST < RD_FS_SLOTS, "the slot inside the table");

    /* t4 */
    uint64_t n = 0, passed = 0, top = 0, equal = 0, apart = 0;
    static const uint32_t kSprite[] = {0xFFFFFFu, 0x00800000u, 0xFFFF0000u, 0xFFFF8000u,
                                       0xFFFFFF00u};
    for (size_t s = 0; s < sizeof(kSprite) / sizeof(kSprite[0]); s++) {
        const float at = zToDepth(kSprite[s], ZSCALE_32F);
        for (uint32_t i = 0; i < 400000u; i++) {
            uint32_t bits = i * 2654435761u;
            float d;
            if (i % 5u == 0u) {
                d = (float)(i * 4099u) * ZSCALE_32F;
            } else if (i % 5u == 1u) {
                d = (1.0f - 1.0f / 256.0f) + (float)(i % 65536u) * (1.0f / 16777216.0f);
            } else if (i % 5u == 2u) {
                d = nextafterf((float)(i * 977u) * ZSCALE_32F, 1.0f);
            } else if (i % 5u == 3u) {
                /* the sprite's own depth and its neighbours (the cells at,
                   in front of and behind the fog's Z) */
                d = (i / 5u) % 3u == 0u ? at : nextafterf(at, (i / 5u) % 3u == 1u ? 0.0f : 2.0f);
            } else {
                memcpy(&d, &bits, sizeof(d));
                d = fabsf(d);
                if (!(d <= 1.0f)) {
                    d = 0.0f;
                }
            }
            uint32_t za = 0, zb = 0, zc = 0;
            const bool a = straightZ(d, kSprite[s], ZSCALE_32F, &za);
            const bool b = ztestZ(d, kSprite[s], ZSCALE_32F, false, &zb);
            if (a != b || (a && za != zb)) {
                CHECK(false, "mirror apart: d %a sprite 0x%X: %d 0x%X / %d 0x%X", (double)d,
                      kSprite[s], a, za, b, zb);
                goto mirrorDone;
            }
            const bool c = ztestZ(d, kSprite[s], ZSCALE_32F, true, &zc);
            n++;
            passed += a;
            top += d >= 1.0f - 1.0f / 256.0f;
            equal += d == at;
            apart += c != a;
        }
    }
mirrorDone:
    printf("mirror: %llu depths, %llu fogged, %llu in the top band, %llu at the sprite's depth "
           "(GREATER apart at %llu)\n",
           (unsigned long long)n, (unsigned long long)passed, (unsigned long long)top,
           (unsigned long long)equal, (unsigned long long)apart);
    CHECK(passed > 0 && passed < n && top > 0 && equal > 0, "the mirror's cases all ran");
    CHECK(apart == equal, "the sabotage apart at the equal depths alone (%llu of %llu)",
          (unsigned long long)apart, (unsigned long long)equal);

    /* t5 */
    char *src = slurp(ICO_SHADER_SRC_DIR "/fog_straight.hlsl");
    CHECK(src != NULL, "fog_straight.hlsl not read");
    if (src) {
        const char *body = strstr(src, "DualOut fog_straight_ps(FogPSIn i)");
        const char *off = body ? strstr(body, "#ifndef FOG_ZTEST") : NULL;
        const char *els = off ? strstr(off, "#else") : NULL;
        const char *end = els ? strstr(els, "#endif") : NULL;
        CHECK(body && off && els && end, "the entry's FOG_ZTEST arms");
        if (end) {
            const char *d0 = strstr(off, "discard;");
            CHECK(d0 && d0 < els, "fog_straight_ps's discard in its arm");
            CHECK(strstr(els, "discard") == NULL, "a discard in the FOG_ZTEST build");
            const char *mn = strstr(end, "z = min(z, zs);");
            CHECK(mn != NULL, "the bound z = min(z, zs) after the arms");
            CHECK(strstr(els, "const uint zs = g_col.x;") < end, "zs in the FOG_ZTEST arm");
        }
        free(src);
    }
    char *cm = slurp(ICO_SHADER_SRC_DIR "/CMakeLists.txt");
    CHECK(cm != NULL, "port/shaders/CMakeLists.txt not read");
    if (cm) {
        int builds = 0;
        for (const char *p = cm; (p = strstr(p, "ico_add_shader(fog_straight_zt_ps ")) != NULL;
             p++) {
            const char *close = strchr(p, ')');
            const char *def = strstr(p, "FOG_ZTEST=1");
            builds += close && def && def < close;
        }
        CHECK(builds == 2, "%d builds of fog_straight_zt_ps with FOG_ZTEST=1 (want 2)", builds);
        free(cm);
    }

    /* t6 */
    uint64_t why[RD_FZT_WHY_COUNT] = {0};
    char text[600];
    rd__fog_zt_line_text(text, sizeof(text), 5, 5, why);
    CHECK(strcmp(text, "fog ztest: 5 of 5 fogs by the depth test, 0 kept") == 0, "line: %s", text);
    why[RD_FZT_WHY_BOUND] = 3;
    rd__fog_zt_line_text(text, sizeof(text), 2, 5, why);
    CHECK(strncmp(text, "fog ztest: 2 of 5 fogs by the depth test, 3 kept (3 not drawn with ",
                  67) == 0 &&
              text[strlen(text) - 1] == ')',
          "line: %s", text);
    CHECK(strcmp(rd__fog_zt_fs_name(RD_FS_FOG_ZTEST), "fog_straight_zt_ps") == 0 &&
              rd__fog_zt_fs_name(RD_FS_FOG_STRAIGHT) == NULL,
          "the entry's name");
    CHECK(!rd__fog_zt_on(), "on without a self-test");
    CHECK(!rd__fog_zt_asked(), "asked by default");
    earlyFog(&k, &cb);
    RdPipeKeyInt kk = k;
    const RhiPipeline pin = {7};
    RhiPipeline pout = rd__fog_zt_turn(&kk, &cb, pin);
    CHECK(pout.id == pin.id && memcmp(&kk, &k, sizeof(k)) == 0, "turned by default");
    uint64_t taken = 9, seen = 9;
    int last = -1;
    rd__fog_zt_counts(&taken, &seen, &last);
    CHECK(taken == 0 && seen == 0, "counted by default: %llu of %llu (want 0 of 0)",
          (unsigned long long)taken, (unsigned long long)seen);
    {
        /* the start-up set: the early form's key, no twin added */
        RdPipeKeyInt set[4];
        set[0] = k;
        CHECK(rd__fog_zt_keys(set, 4, 1, 1) == 1, "a start-up key of it by default");
    }
    rd__fog_zt_force(1); /* the bench's row on: asked, no self-test passed */
    CHECK(rd__fog_zt_asked() && !rd__fog_zt_on(), "the bench's row: asked, not on");
    kk = k;
    pout = rd__fog_zt_turn(&kk, &cb, pin);
    CHECK(pout.id == pin.id && memcmp(&kk, &k, sizeof(k)) == 0, "turned without a device");
    rd__fog_zt_counts(&taken, &seen, &last);
    CHECK(taken == 0 && seen == 1 && last == RD_FZT_WHY_TEST,
          "counts %llu of %llu, last %d (want 0 of 1, its self-test)", (unsigned long long)taken,
          (unsigned long long)seen, last);
    rd__fog_zt_text(text, sizeof(text));
    CHECK(strncmp(text,
                  "fog ztest off (self-test not run): 0 of 1 fogs by fog_straight_zt_ps; "
                  "last kept: its self-test",
                  94) == 0,
          "stats: %s", text);
    rd__fog_zt_force(-1);
    CHECK(!rd__fog_zt_asked(), "asked after the bench's row");

    /* t7 */
    CHECK(RD_FOG_ZTEST_DEFAULT == 0, "RD_FOG_ZTEST_DEFAULT %d (want 0)", RD_FOG_ZTEST_DEFAULT);
    const char *word = getenv("ICO_RD_FOG_ZTEST");
    if (argc < 2) {
        CHECK(0, "no log path: rd_fog_ztest_test <log>");
    } else if (word && word[0]) {
        printf("t7 not run: ICO_RD_FOG_ZTEST=%s is set\n", word);
    } else if (!freopen(argv[1], "w", stderr)) {
        CHECK(0, "could not write %s", argv[1]);
    } else {
        rd__fog_zt_init();
        fflush(stderr);
        char *log = slurp(argv[1]);
        const char *line =
            log ? strstr(log, "rd: fog ztest: the fog's Z test by the depth test") : NULL;
        const char *eol = line ? strchr(line, '\n') : NULL;
        const char *want = ": off (the build's default, off in every build: a test switch, "
                           "ICO_RD_FOG_ZTEST=1 asks for it; self-test not run yet)";
        const size_t wn = strlen(want);
        CHECK(line && eol && (size_t)(eol - line) > wn && strncmp(eol - wn, want, wn) == 0,
              "the start's state line: %.*s", line && eol ? (int)(eol - line) : 4,
              line && eol ? line : "none");
        CHECK(!rd__fog_zt_asked() && !rd__fog_zt_on() && rd__fog_zt_test_state(NULL) == 0,
              "after the start: asked %d, on %d, self-test %d (want 0, 0, 0)", rd__fog_zt_asked(),
              rd__fog_zt_on(), rd__fog_zt_test_state(NULL));
        free(log);
    }

    printf("rd_fog_ztest_test: %s (%d failures)\n", failures ? "FAILED" : "ok", failures);
    return failures ? 1 : 0;
}
