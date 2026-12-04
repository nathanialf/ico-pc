/* rd_date_area_test.c: the DATE snapshot's pass over the texels it takes
 * alone (rd_date_area.c).
 *
 *   rd_date_area_test cpu       (ctest rd_date_area): the gate; the switch's
 *                               words; the pass's area and load op over
 *                               takes inside and outside the pass, the
 *                               sabotage's one texel right; without a
 *                               device a pass kept whole and counted, the
 *                               self-test asking nothing, the --stats words
 *   rd_date_area_test selftest  (ctest rd_date_area_selftest,
 *                               ICO_RD_DATE_AREA=1): the start-up self-test
 *                               passed on the device, the unit on, no
 *                               validation error
 *   rd_date_area_test sabotage  (ctest rd_date_area_sabotage,
 *                               ICO_RD_DATE_AREA=sabotage): the self-test
 *                               refused, the unit off
 * A device mode without a usable Vulkan device: SKIP (77). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_date_area.h"
#include "rd_internal.h"
#include "vk/rhi_vk.h"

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

static void testGate(void)
{
    CHECK(rd__date_area_why(1, 1, 1) == RD_DTA_WHY_NONE, "asked, Vulkan, passed: over the area");
    CHECK(rd__date_area_why(0, 1, 1) == RD_DTA_WHY_OFF, "not asked: off");
    CHECK(rd__date_area_why(1, 0, 1) == RD_DTA_WHY_BACKEND, "not Vulkan");
    CHECK(rd__date_area_why(1, 1, 0) == RD_DTA_WHY_TEST, "the self-test not run");
    CHECK(rd__date_area_why(1, 1, 2) == RD_DTA_WHY_TEST, "the self-test failed");
    CHECK(rd__date_area_why(0, 0, 0) == RD_DTA_WHY_OFF, "off first");
    for (int w = 0; w < RD_DTA_WHY_COUNT; w++) {
        CHECK(strcmp(rd__date_area_why_text(w), "?") != 0, "why %d has words", w);
    }
    CHECK(strcmp(rd__date_area_why_text(RD_DTA_WHY_COUNT), "?") == 0, "past the reasons");
}

static void testEnv(void)
{
    CHECK(rd__date_area_env("0") == 0, "0");
    CHECK(rd__date_area_env("off") == 0, "off");
    CHECK(rd__date_area_env("1") == 1, "1");
    CHECK(rd__date_area_env("on") == 1, "on");
    CHECK(rd__date_area_env("sabotage") == 2, "sabotage");
    CHECK(rd__date_area_env("") == -1, "empty: unset");
    CHECK(rd__date_area_env("yes") == -1, "another word: unset");
}

/* the snapshot's pass as rd_date_cut.c begins it: the snapshot's colour,
   loaded, the whole of it */
static RhiRenderPassDesc snapPass(uint32_t w, uint32_t h)
{
    RhiRenderPassDesc p;
    memset(&p, 0, sizeof(p));
    p.color[0].texture = (RhiTexture){7};
    p.color[0].load = RHI_LOAD_LOAD;
    p.colorCount = 1;
    p.width = w;
    p.height = h;
    return p;
}

static bool sameRect(RhiRect a, RhiRect b)
{
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

static void testForm(void)
{
    /* the Pixel 4 XL's snapshot (SCENE 3042 x 1440) and the play frames'
       take (889 x 1068 in the 10 s lines), at an odd place */
    RhiRenderPassDesc p = snapPass(3042, 1440);
    const RhiRect take = {1077, 301, 889, 1068};
    CHECK(rd__date_area_form(&p, take, false), "a part of the target taken");
    CHECK(sameRect(p.area, take), "the area is the take");
    CHECK(p.color[0].load == RHI_LOAD_DONT_CARE, "the colour not loaded");
    CHECK(p.color[0].store == RHI_STORE_STORE, "the colour stored");
    CHECK(p.width == 3042 && p.height == 1440, "the pass's size kept (the viewport's)");
    /* the whole target: an area of the whole size, not loaded */
    p = snapPass(3042, 1440);
    CHECK(rd__date_area_form(&p, (RhiRect){0, 0, 3042, 1440}, false), "the whole target");
    CHECK(sameRect(p.area, (RhiRect){0, 0, 3042, 1440}) && p.color[0].load == RHI_LOAD_DONT_CARE,
          "the whole target's area, not loaded");
    /* the last texel column and row */
    p = snapPass(64, 32);
    CHECK(rd__date_area_form(&p, (RhiRect){63, 31, 1, 1}, false), "the last texel");
    /* refused, the pass unchanged: empty, outside, past an edge, no colour */
    static const RhiRect kBad[] = {{0, 0, 0, 5},  {0, 0, 5, 0},  {-1, 0, 4, 4}, {0, -1, 4, 4},
                                   {61, 0, 4, 4}, {0, 30, 4, 4}, {64, 0, 1, 1}, {0, 32, 1, 1}};
    for (size_t i = 0; i < sizeof(kBad) / sizeof(kBad[0]); i++) {
        p = snapPass(64, 32);
        const RhiRenderPassDesc before = p;
        CHECK(!rd__date_area_form(&p, kBad[i], false), "take %zu refused", i);
        CHECK(memcmp(&p, &before, sizeof(p)) == 0, "take %zu: the pass unchanged", i);
    }
    p = snapPass(64, 32);
    p.colorCount = 0;
    CHECK(!rd__date_area_form(&p, (RhiRect){0, 0, 4, 4}, false), "no colour attachment");
    CHECK(!rd__date_area_form(NULL, (RhiRect){0, 0, 4, 4}, false), "no pass");
    /* the sabotage: one texel right, cut to the pass; a one-texel take on
       the last column leaves nothing */
    p = snapPass(64, 32);
    CHECK(rd__date_area_form(&p, (RhiRect){13, 7, 20, 9}, true), "the sabotage's area");
    CHECK(sameRect(p.area, (RhiRect){14, 7, 20, 9}), "one texel right");
    p = snapPass(64, 32);
    CHECK(rd__date_area_form(&p, (RhiRect){40, 0, 24, 9}, true), "the sabotage at the edge");
    CHECK(sameRect(p.area, (RhiRect){41, 0, 23, 9}), "cut to the pass");
    p = snapPass(64, 32);
    CHECK(!rd__date_area_form(&p, (RhiRect){63, 0, 1, 9}, true), "nothing left: refused");
}

static void testNoDevice(void)
{
    rd__date_area_init();
    uint64_t taken = 9, part = 9, kept = 9;
    rd__date_area_counts(&taken, &part, &kept);
    CHECK(taken == 0 && part == 0 && kept == 0, "init: nothing counted");
    CHECK(!rd__date_area_on(), "no device: off");
    RhiRenderPassDesc p = snapPass(3042, 1440);
    const RhiRenderPassDesc before = p;
    CHECK(!rd__date_area_pass(&p, (RhiRect){10, 10, 100, 100}), "no device: the whole target");
    CHECK(memcmp(&p, &before, sizeof(p)) == 0, "the pass unchanged");
    rd__date_area_counts(&taken, &part, &kept);
    CHECK(taken == 0 && part == 0 && kept == 1, "one pass kept whole (%llu, %llu, %llu)",
          (unsigned long long)taken, (unsigned long long)part, (unsigned long long)kept);
    rd__date_area_force(1);
    CHECK(!rd__date_area_on(), "the bench's on without a device or self-test: still off");
    rd__date_area_force(-1);
    CHECK(rd__date_area_selftest(), "no renderer up: nothing asked of the self-test");
    CHECK(rd__date_area_test_state(NULL) == 0, "the self-test not run");
    char text[512];
    rd__date_area_text(text, sizeof text);
    printf("  --stats: %s\n", text);
    static const char kWant[] = "date area off (self-test not run): 0 of 1 DATE snapshots over "
                                "their area, 0 of them a part of the target";
    CHECK(strcmp(text, kWant) == 0, "the stats words: %s", text);
}

static int device(bool sabotage)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ENHANCED;
    st.aspect = 16.0f / 9.0f;
    st.sceneScale = 2.0f;
    st.fullPixel = 1;
    st.outputWidth = 1280;
    st.outputHeight = 720;
    if (!rd_init(640, 448, &st, NULL)) {
        printf("rd_date_area_test: SKIP: no usable Vulkan device\n");
        return failures ? 1 : 77;
    }
    const bool passed = rd__date_area_selftest();
    const char *words = NULL;
    const int state = rd__date_area_test_state(&words);
    printf("  the start-up self-test: %s\n", words);
    if (sabotage) {
        CHECK(!passed && state == 2 && strncmp(words, "failed", 6) == 0,
              "the sabotaged self-test refused: %s", words);
        CHECK(!rd__date_area_on(), "the unit off after a refused self-test");
    } else {
        CHECK(passed && state == 1, "the start-up self-test passed: %s", words);
        CHECK(rd__date_area_on(), "the unit on (ICO_RD_DATE_AREA=1)");
        char text[400];
        rd__date_area_text(text, sizeof text);
        printf("  --stats: %s\n", text);
        CHECK(strncmp(text, "date area on (self-test passed", 30) == 0, "the stats words: %s",
              text);
    }
    CHECK(rhi_vk_validation_error_count() == 0, "%u validation errors",
          rhi_vk_validation_error_count());
    rd_shutdown();
    return -1;
}

int main(int argc, char **argv)
{
    printf("rd_date_area_test\n");
    const char *mode = argc > 1 ? argv[1] : "cpu";
    testGate();
    testEnv();
    testForm();
    if (strcmp(mode, "cpu") == 0) {
        testNoDevice();
    } else {
        const int skip = device(strcmp(mode, "sabotage") == 0);
        if (skip >= 0) {
            return skip;
        }
    }
    if (failures) {
        printf("rd_date_area_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_date_area_test: ok\n");
    return 0;
}
