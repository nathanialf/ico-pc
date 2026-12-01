/* rd_glow_band_test.c: the glow's rows pass over the lamps' rows alone
 * (rd_glow_band.c), CPU only.
 *
 *   1. the verdict from each input: the switch, each of the lamps' answers
 *      (rd__lamps_lit_rows' RD_LAMPS_LIT_*), the source's format (TEXA),
 *      the rows (an empty band, a band, every row, rows past the target);
 *   2. ICO_RD_GLOW_BAND=1: asked;
 *   3. without a device: off, a rows pass asked over every row and counted
 *      as off, the self-test asks nothing, the --stats words. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_glow_band.h"
#include "rd_internal.h"
#include "rd_lamps.h"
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

static void testWhy(void)
{
    const uint32_t rgba = (uint32_t)ICO_TEXFMT_RGBA32;
    /* the phone's lamps: the top band of WORK2's 1440 rows */
    CHECK(rd__glow_band_why(true, RD_LAMPS_LIT_ROWS, rgba, 1440, 0, 498) == RD_GBAND_WHY_NONE,
          "a band of the top rows: taken");
    CHECK(rd__glow_band_why(true, RD_LAMPS_LIT_ROWS, rgba, 1440, 700, 1100) == RD_GBAND_WHY_NONE,
          "a band in the middle: taken");
    CHECK(rd__glow_band_why(true, RD_LAMPS_LIT_ROWS, rgba, 1440, 0, 0) == RD_GBAND_WHY_NONE,
          "no lamp on WORK2: taken, nothing drawn");
    CHECK(rd__glow_band_why(true, RD_LAMPS_LIT_ROWS, rgba, 1440, 0, 1440) == RD_GBAND_WHY_WHOLE,
          "every row lit: drawn whole");
    CHECK(rd__glow_band_why(false, RD_LAMPS_LIT_ROWS, rgba, 1440, 0, 498) == RD_GBAND_WHY_OFF,
          "off: whole");
    CHECK(rd__glow_band_why(true, RD_LAMPS_LIT_PLAN, rgba, 1440, 0, 1440) == RD_GBAND_WHY_PLAN,
          "not a lamps picture");
    CHECK(rd__glow_band_why(true, RD_LAMPS_LIT_BOX, rgba, 1440, 0, 1440) == RD_GBAND_WHY_BOX,
          "a box not known");
    CHECK(rd__glow_band_why(true, RD_LAMPS_LIT_CLEAR, rgba, 1440, 0, 1440) == RD_GBAND_WHY_CLEAR,
          "WORK2's passes not the fill's clear, then loads");
    CHECK(rd__glow_band_why(true, RD_LAMPS_LIT_ORDER, rgba, 1440, 0, 1440) == RD_GBAND_WHY_ORDER,
          "not the scan's reduction");
    CHECK(rd__glow_band_why(true, RD_LAMPS_LIT_COUNT, rgba, 1440, 0, 498) == RD_GBAND_WHY_ORDER,
          "an answer it does not know: whole");
    CHECK(rd__glow_band_why(true, RD_LAMPS_LIT_ROWS, (uint32_t)ICO_TEXFMT_RGB24, 1440, 0, 498) ==
              RD_GBAND_WHY_TEXA,
          "a 24-bit source: TEXA may lift a zero texel, whole");
    CHECK(rd__glow_band_why(true, RD_LAMPS_LIT_ROWS, rgba, 1440, 0, 1441) == RD_GBAND_WHY_ORDER,
          "rows past the target: whole");
    CHECK(rd__glow_band_why(true, RD_LAMPS_LIT_ROWS, rgba, 1440, 600, 500) == RD_GBAND_WHY_ORDER,
          "a band upside down: whole");
    CHECK(rd__glow_band_why(true, RD_LAMPS_LIT_ROWS, rgba, 0, 0, 0) == RD_GBAND_WHY_ORDER,
          "no rows: whole");
    for (int w = 0; w < RD_GBAND_WHY_COUNT; w++) {
        CHECK(strcmp(rd__glow_band_why_text(w), "?") != 0, "reason %d has words", w);
    }
    CHECK(strcmp(rd__glow_band_why_text(RD_GBAND_WHY_COUNT), "?") == 0, "past the reasons: ?");
}

static void testNoDevice(void)
{
    rd__glow_band_init();
    CHECK(rd__glow_band_env() == 1, "ICO_RD_GLOW_BAND=1 read as 1");
    CHECK(rd__glow_band_asked(), "ICO_RD_GLOW_BAND=1: asked");
    CHECK(!rd__glow_band_on(), "no device: off");
    rd__glow_band_force(1);
    CHECK(!rd__glow_band_on(), "the bench's on without a self-test: still off");
    rd__glow_band_force(-1);
    CHECK(rd__glow_band_selftest(), "no renderer up: nothing asked of the self-test");
    const char *words = NULL;
    CHECK(rd__glow_band_test_state(&words) == -1 && strcmp(words, "not run") == 0,
          "the self-test not run (%s)", words ? words : "-");
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.mode[1] = (uint32_t)ICO_TEXFMT_RGBA32 << 8;
    uint32_t y0 = 7, y1 = 7;
    CHECK(!rd__glow_band_rows(&cb, 1440, &y0, &y1), "off: the rows pass over every row");
    CHECK(y0 == 0 && y1 == 1440, "every row: 0 to 1440 (%u to %u)", y0, y1);
    uint64_t banded = 9, whole = 9, drawn = 9, all = 9;
    rd__glow_band_counts(&banded, &whole, &drawn, &all);
    CHECK(banded == 0 && whole == 1 && drawn == 1440 && all == 1440,
          "counted: %llu banded, %llu whole, %llu of %llu rows", (unsigned long long)banded,
          (unsigned long long)whole, (unsigned long long)drawn, (unsigned long long)all);
    char text[512];
    rd__glow_band_text(text, sizeof text);
    printf("  --stats: %s\n", text);
    static const char kWant[] =
        "glow band off (self-test not run): 0 glow rows passes over the lamps' rows alone (1440 "
        "of 1440 rows drawn), 1 over every row (0 not a lamps picture, 0 a box not known, 0 "
        "WORK2's passes, 0 order, 0 every row lit)";
    CHECK(strcmp(text, kWant) == 0, "the stats words: %s", text);
    rd__glow_band_line(); /* the 10 s line: not said (only passes off) */
}

int main(void)
{
    printf("rd_glow_band_test\n");
#ifdef _WIN32
    _putenv("ICO_RD_GLOW_BAND=1");
#else
    setenv("ICO_RD_GLOW_BAND", "1", 1);
#endif
    testWhy();
    testNoDevice();
    if (failures) {
        printf("rd_glow_band_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_glow_band_test: ok\n");
    return 0;
}
