/* rd_aura_band_test.c: the aura's paste by its band alone on a device without
 * the local read (rd_aura_paste.c, rd_fx_plan.c fxAuraSplitSnap,
 * rd_aura_band.c; docs/port/RENDER_POST.md, "The aura's paste as its constant
 * part").
 *
 *   rd_aura_band_test
 *
 * The scene is rd_aura_frame.c's: cells of 64 colours and alphas under the
 * aura's chain with no aura object, the paste reading a bright colour in the
 * rows at the bottom.  At Original 1x and Enhanced 2x at 4:3, and Original 1x
 * and Enhanced 2x at 16:9, the frame is replayed with the paste whole and as
 * the device's class draws it:
 *
 *   bytes   every texel of SCENE and of FEED128 the same, all four channels
 *   count   the rows of SCENE the paste shades: all of them whole, at most a
 *           quarter by the band; one paste split, none read whole
 *   check   the start-up check passes and leaves the form on; with the band
 *           drawn as the alpha alone (its sabotage) it refuses at a texel, so
 *           the band matters, and the paste is drawn whole again
 *
 *   loss    for a start after a lost one (ICO_LOSS_ROW) the form is off
 *
 * On a device with the local read (the twin _local) the paste is split there
 * already: the same bytes and count, and the check runs nothing.
 *
 * Any backend (its OpenGL, OpenGL 4.3 and OpenGL ES twins); 77 without a
 * device. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_aura_band.h"
#include "rd_aura_frame.h"
#include "rd_aura_paste.h"
#include "rd_internal.h"

static int s_fail;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

typedef struct Shot {
    uint8_t *px[2]; /* SCENE, FEED128 */
    uint32_t w[2], h[2];
    uint32_t split, band, rows, kept, why;
} Shot;

static Shot take(const RdFrame *f)
{
    static const RdTargetId kRead[2] = {RD_TARGET_SCENE, RD_TARGET_FEED128};
    Shot s;
    memset(&s, 0, sizeof(s));
    CHECK(rd__replay_frame(f, 0, false), "the frame not replayed");
    s.split = g_rdPerf.auraPasteSplit;
    s.band = g_rdPerf.auraPasteBand;
    s.rows = g_rdPerf.auraPasteRows;
    s.kept = g_rdPerf.auraPasteKept;
    s.why = g_rdPerf.auraPasteWhy;
    for (int i = 0; i < 2; i++) {
        const RdTargetRec *t = rd__target_rec(rd_target(kRead[i]).id);
        const size_t n = t ? (size_t)t->tw * t->th * 4u : 0;
        s.px[i] = malloc(n + 4);
        if (!s.px[i] || !rd__read_target(rd_target(kRead[i]), s.px[i], n, &s.w[i], &s.h[i])) {
            printf("FAIL: target %d not read back\n", i);
            exit(1);
        }
    }
    return s;
}

static void drop(Shot *s)
{
    free(s->px[0]);
    free(s->px[1]);
}

/* the texels of target i that differ; *first the first row that holds one */
static size_t differ(const Shot *a, const Shot *b, int i, uint32_t *first)
{
    size_t n = 0;
    *first = a->h[i];
    CHECK(a->w[i] == b->w[i] && a->h[i] == b->h[i], "the sizes");
    for (size_t k = 0; k < (size_t)a->w[i] * a->h[i]; k++) {
        if (memcmp(a->px[i] + 4 * k, b->px[i] + 4 * k, 4) != 0) {
            const uint32_t y = (uint32_t)(k / a->w[i]);
            *first = y < *first ? y : *first;
            n++;
        }
    }
    return n;
}

static void sabotage(bool on)
{
#ifdef _WIN32
    _putenv_s("ICO_RD_AURA_PASTE", on ? "sabotage" : "");
#else
    if (on) {
        setenv("ICO_RD_AURA_PASTE", "sabotage", 1);
    } else {
        unsetenv("ICO_RD_AURA_PASTE");
    }
#endif
}

static void lossRow(bool on)
{
#ifdef _WIN32
    _putenv_s("ICO_LOSS_ROW", on ? "1" : "");
#else
    if (on) {
        setenv("ICO_LOSS_ROW", "1", 1);
    } else {
        unsetenv("ICO_LOSS_ROW");
    }
#endif
}

static void at(const char *name, RdPreset preset, float scale, float aspect)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.outputWidth = 640;
    st.outputHeight = (uint32_t)(640.0f / aspect);
    st.aspect = aspect;
    st.preset = preset;
    st.sceneScale = scale;
    rd_set_settings(&st);
    rd_begin_frame();
    rd_end_frame(0);
    static RdFrame f;
    CHECK(rd__aura_frame_build(&f, RD_AURA_FRAME_CHAIN), "%s: the frame not built", name);
    rd__aura_paste_force(0);
    Shot whole = take(&f);
    rd__aura_paste_force(-1);
    Shot band = take(&f);
    rd__frame_free(&f);
    const uint32_t h = whole.h[0];
    const uint32_t shaded0 = whole.split ? whole.band : h, shaded1 = band.split ? band.band : h;
    uint32_t row = 0, feed = 0;
    const size_t d = differ(&whole, &band, 0, &row), df = differ(&whole, &band, 1, &feed);
    printf("%s: SCENE %ux%u: the paste shades %u rows whole, %u as this device draws it (%u split, "
           "%u read whole: %s); %zu texels of SCENE differ, %zu of FEED128\n",
           name, whole.w[0], h, shaded0, shaded1, band.split, band.kept,
           rd__aura_paste_why_text((int)band.why), d, df);
    CHECK(whole.split == 0 && whole.kept == 1, "%s: the paste asked whole was split", name);
    CHECK(band.split == 1 && band.kept == 0, "%s: the paste is drawn whole", name);
    CHECK(shaded1 > 0 && shaded1 * 4u <= h && band.rows + band.band == h,
          "%s: the paste shades %u of %u rows: more than a quarter", name, shaded1, h);
    CHECK(d == 0 && df == 0, "%s: the bytes differ from SCENE's row %u", name, row);
    drop(&whole);
    drop(&band);
}

int main(void)
{
    rd__set_not_implemented_fatal(true);
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.outputWidth = 640;
    st.outputHeight = 480;
    st.aspect = 4.0f / 3.0f;
    st.preset = RD_PRESET_ORIGINAL;
    st.sceneScale = 1.0f;
    if (!rd_init(512, 448, &st, NULL)) {
        printf("rd_aura_band_test: SKIP: no device\n");
        return 77;
    }
    const bool local = g_rd.profile.fxDstLocal && g_rd.layoutLocal.id;
    printf("the device: local read %s, UINT views of SCENE %s\n", local ? "yes" : "no",
           g_rd.profile.uintViewScene ? "yes" : "no");
    at("original 4:3", RD_PRESET_ORIGINAL, 1.0f, 4.0f / 3.0f);
    at("original 16:9", RD_PRESET_ORIGINAL, 1.0f, 16.0f / 9.0f);
    at("enhanced 2x 16:9", RD_PRESET_ENHANCED, 2.0f, 16.0f / 9.0f);
    at("enhanced 2x 4:3", RD_PRESET_ENHANCED, 2.0f, 4.0f / 3.0f);

    /* the check */
    const char *words = NULL;
    CHECK(rd__aura_band_selftest(), "the check refused");
    const int state = rd__aura_band_state(&words);
    printf("check: %d, %s\n", state, words);
    CHECK(state == (local ? 2 : 1), "the check's state is %d", state);
    CHECK(g_rd.profile.auraBand, "the check left the form off");
    at("after the check", RD_PRESET_ORIGINAL, 1.0f, 4.0f / 3.0f);
    CHECK(local || strstr(words, "every column of rows") != NULL,
          "the check does not say what it compared");

    /* a start after a lost one: off, no check failed; the tests' word over it */
    lossRow(true);
    CHECK(rd__aura_band_selftest(), "after a lost start: the check says it failed");
    (void)rd__aura_band_state(&words);
    printf("after a lost start: %s\n", words);
    CHECK(g_rd.profile.auraBand == local && rd__aura_band_state(NULL) == (local ? 2 : 0),
          "after a lost start: the form is %s", g_rd.profile.auraBand ? "on" : "off");
    lossRow(false);
    g_rd.profile.auraBand = true;
    if (!local) {
        sabotage(true);
        const bool passed = rd__aura_band_selftest();
        sabotage(false);
        (void)rd__aura_band_state(&words);
        printf("sabotaged: %s\n", words);
        CHECK(!passed && !g_rd.profile.auraBand && rd__aura_band_state(NULL) == 0,
              "the check passed a band drawn as the alpha alone");
        CHECK(strstr(words, "failed at row") != NULL, "refused for another reason");
        static RdFrame f;
        CHECK(rd__aura_frame_build(&f, RD_AURA_FRAME_CHAIN), "the frame not built");
        Shot s = take(&f);
        rd__frame_free(&f);
        CHECK(s.split == 0 && s.kept == 1 && s.why == RD_AP_WHY_LOCAL,
              "refused, and still drawn by the band");
        drop(&s);
    }
    rd_shutdown();
    printf("rd_aura_band_test: %s\n", s_fail ? "FAILED" : "ok");
    return s_fail ? 1 : 0;
}
