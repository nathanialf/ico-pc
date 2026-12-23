/* rd_start_lost_test.c: a graphics device lost in the start-up checks
 * leaves no result behind (issue 243), in the game's order: the VU
 * pre-pass's self-test on a device taken as lost (rhi__test_lost_fake), the
 * fog's and every check after it, the rate card, the start-up pipelines.
 *   lost    neither ICO_CHECKS_FILE nor ICO_RATECARD_FILE is written, no
 *           start-up pipeline made;
 *   inside  the loss inside the rate card (ICO_RD_RATECARD_SABOTAGE=lost):
 *           its file says "measuring" (a bad end inside it), never "done";
 *   sound   the control: the same steps on a sound device write both files
 *           (the rate card "done", a check "passed").
 * -> lost|inside|sound; the files' paths from the environment.  Exits 0
 * passed, 1 failed, 77 skipped (no device). */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd.h"
#include "rd_internal.h"
#include "rd_ratecard.h"

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #c);                                    \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

/* the file's text, "" when there is none */
static const char *text(const char *env)
{
    static char buf[2][65536];
    static int at;
    char *b = buf[at++ & 1];
    const char *path = getenv(env);
    FILE *f = path ? fopen(path, "rb") : NULL;
    b[0] = '\0';
    if (f) {
        b[fread(b, 1, sizeof(buf[0]) - 1, f)] = '\0';
        fclose(f);
    }
    return b;
}

int main(int argc, char **argv)
{
    const char *mode = argc == 2 ? argv[1] : "";
    const bool lost = strcmp(mode, "lost") == 0, inside = strcmp(mode, "inside") == 0;
    const char *checks = getenv("ICO_CHECKS_FILE"), *card = getenv("ICO_RATECARD_FILE");
    if ((!lost && !inside && strcmp(mode, "sound") != 0) || !checks || !card) {
        printf("usage: ICO_CHECKS_FILE=.. ICO_RATECARD_FILE=.. rd_start_lost_test "
               "lost|inside|sound\n");
        return 2;
    }
    (void)remove(checks);
    (void)remove(card);
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ORIGINAL;
    st.aspect = 4.0f / 3.0f;
    st.sceneScale = 1.0f;
    st.outputWidth = 640;
    st.outputHeight = 480;
    if (!rd_init(640, 448, &st, NULL)) {
        printf("rd_start_lost_test: SKIP: no usable device\n");
        return 77;
    }
    (void)rd_blend_selftest();
    if (lost) {
        rhi__test_lost_fake(true);
    }
    if (!inside) {
        (void)rd_vuprepass_selftest();
        (void)rd_fog_selftest();
    }
    rd_rate_card();
    if (lost) {
        const uint32_t made = rd_precreate_pipelines();
        CHECK(made == 0, "%u start-up pipelines made on a lost device", (unsigned)made);
        CHECK(text("ICO_CHECKS_FILE")[0] == '\0', "check results kept: %.200s",
              text("ICO_CHECKS_FILE"));
        CHECK(text("ICO_RATECARD_FILE")[0] == '\0', "a rate card kept: %.200s",
              text("ICO_RATECARD_FILE"));
    } else if (inside) {
        CHECK(strncmp(text("ICO_RATECARD_FILE"), "measuring ", 10) == 0,
              "the rate card's file: %.200s", text("ICO_RATECARD_FILE"));
    } else {
        CHECK(strncmp(text("ICO_RATECARD_FILE"), "done ", 5) == 0, "the rate card's file: %.200s",
              text("ICO_RATECARD_FILE"));
        CHECK(strstr(text("ICO_CHECKS_FILE"), "\tpassed\t") != NULL, "no check result kept");
    }
    rhi__test_lost_fake(false);
    rd_shutdown();
    printf("rd_start_lost_test %s: %s\n", mode, s_fail ? "FAILED" : "ok");
    return s_fail ? 1 : 0;
}
