/* rd_depth_alone_test.c: SCENE's depth copied without its stencil
 * (rd_depth_alone.c), CPU only.
 *
 *   1. the gate: off where not asked, not Vulkan, the self-test not passed;
 *      the depth alone only with all three;
 *   2. ICO_RD_DEPTH_ALONE's words: 0, 1, on, off, sabotage, else unset;
 *   3. without a device: a copy picked keeps both aspects and is counted,
 *      the self-test asks nothing of a renderer that is not up, the --stats
 *      words. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_depth_alone.h"
#include "rd_internal.h"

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
    CHECK(rd__depth_alone_why(1, 1, 1) == RD_DA_WHY_NONE, "asked, Vulkan, passed: the depth alone");
    CHECK(rd__depth_alone_why(0, 1, 1) == RD_DA_WHY_OFF, "not asked: off");
    CHECK(rd__depth_alone_why(1, 0, 1) == RD_DA_WHY_BACKEND, "not Vulkan");
    CHECK(rd__depth_alone_why(1, 1, 0) == RD_DA_WHY_TEST, "the self-test not run");
    CHECK(rd__depth_alone_why(1, 1, 2) == RD_DA_WHY_TEST, "the self-test failed");
    CHECK(rd__depth_alone_why(0, 0, 0) == RD_DA_WHY_OFF, "off first");
    for (int w = 0; w < RD_DA_WHY_COUNT; w++) {
        CHECK(strcmp(rd__depth_alone_why_text(w), "?") != 0, "why %d has words", w);
    }
    CHECK(strcmp(rd__depth_alone_why_text(RD_DA_WHY_COUNT), "?") == 0, "past the reasons");
}

static void testEnv(void)
{
    CHECK(rd__depth_alone_env("0") == 0, "0");
    CHECK(rd__depth_alone_env("off") == 0, "off");
    CHECK(rd__depth_alone_env("1") == 1, "1");
    CHECK(rd__depth_alone_env("on") == 1, "on");
    CHECK(rd__depth_alone_env("sabotage") == 2, "sabotage");
    CHECK(rd__depth_alone_env("") == -1, "empty: unset");
    CHECK(rd__depth_alone_env("yes") == -1, "another word: unset");
}

static void testNoDevice(void)
{
    rd__depth_alone_init();
    uint64_t taken = 9, kept = 9;
    rd__depth_alone_counts(&taken, &kept);
    CHECK(taken == 0 && kept == 0, "init: no copy counted (%llu, %llu)", (unsigned long long)taken,
          (unsigned long long)kept);
    CHECK(!rd__depth_alone_on(), "no device: off");
    CHECK(!rd__depth_alone_pick("rd fog depth"), "no device: both aspects");
    rd__depth_alone_counts(&taken, &kept);
    CHECK(taken == 0 && kept == 1, "one copy kept (%llu, %llu)", (unsigned long long)taken,
          (unsigned long long)kept);
    rd__depth_alone_force(1);
    CHECK(!rd__depth_alone_on(), "the bench's on without a device or self-test: still off");
    rd__depth_alone_force(-1);
    CHECK(rd__depth_alone_selftest(), "no renderer up: nothing asked of the self-test");
    CHECK(rd__depth_alone_test_state(NULL) == 0, "the self-test not run");
    char text[512];
    rd__depth_alone_text(text, sizeof text);
    printf("  --stats: %s\n", text);
    static const char kWant[] = "depth alone off (self-test not run): 0 of 1 depth copies without "
                                "their stencil";
    CHECK(strcmp(text, kWant) == 0, "the stats words: %s", text);
}

int main(void)
{
    printf("rd_depth_alone_test\n");
    testGate();
    testEnv();
    testNoDevice();
    if (failures) {
        printf("rd_depth_alone_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_depth_alone_test: ok\n");
    return 0;
}
