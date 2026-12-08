/*
 * port/platform/test/gles_probe_test.c
 *
 * The OpenGL ES probe (gles_probe.h) on the host's own driver (llvmpipe on
 * CI and the build hosts): ctest gles_probe.  Skipped (77) where the host
 * has no EGL or OpenGL ES library (libgles2 not installed).
 *
 *  - the cache's text, back and forth, and texts that are not one;
 *  - a probe: an OpenGL ES 3 context, every requirement met on llvmpipe
 *    (CAN), its line and key, its time;
 *  - the same probe with that result as its cache: taken from the cache,
 *    no context made;
 *  - with GL_EXT_clip_control faked away (ICO_GL_FAKE_NO_EXT, as the
 *    renderer reads it): CANNOT, the line naming clip control, the cache
 *    not used;
 *  - the Graphics API row from each verdict (gl_switch_rule.h
 *    ico_gles_row_names): OpenGL ES listed after CAN only.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gl_switch_rule.h"
#include "gles_probe.h"

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            failures++;                                                                            \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

static int listsEs(int verdict)
{
    static const char *const all[] = {"vulkan", "opengles"};
    const char *out[2];
    const int n = ico_gles_row_names(all, 2, verdict, "vulkan", out);

    return n == 2 && strcmp(out[1], "opengles") == 0;
}

static void testCache(void)
{
    GlesProbeResult a, b;
    char text[GLES_PROBE_TEXT + GLES_PROBE_KEY + 128];

    memset(&a, 0, sizeof(a));
    a.verdict = ICO_GLES_PROBE_CANNOT;
    a.major = 3;
    a.minor = 1;
    snprintf(a.key, sizeof(a.key), "EGL Mesa 1.5; 4 driver libraries 0123456789abcdef");
    snprintf(a.line, sizeof(a.line), "cannot run: the driver lacks clip control");
    CHECK(gles_probe_cache_format(&a, text, sizeof(text)) == 0, "format");
    CHECK(gles_probe_cache_parse(text, &b) == 0 && b.verdict == a.verdict && b.major == 3 &&
              b.minor == 1 && strcmp(b.key, a.key) == 0 && strcmp(b.line, a.line) == 0,
          "round trip: %s", text);
    CHECK(gles_probe_cache_parse("ico-pc gles probe 2\nkey k\nverdict 1\n", &b) != 0,
          "another version");
    CHECK(gles_probe_cache_parse("ico-pc gles probe 1\nkey \nverdict 1\n", &b) != 0, "no key");
    CHECK(gles_probe_cache_parse("ico-pc gles probe 1\nkey k\nverdict 0\n", &b) != 0,
          "a pending verdict is never cached");
    CHECK(gles_probe_cache_parse(NULL, &b) != 0, "NULL");
}

int main(void)
{
    static GlesProbeResult first, again, faked;

    testCache();
    CHECK(!listsEs(ICO_GLES_PROBE_PENDING) && !listsEs(ICO_GLES_PROBE_CANNOT) &&
              !listsEs(ICO_GLES_PROBE_NONE) && listsEs(ICO_GLES_PROBE_CAN),
          "the row lists OpenGL ES after CAN alone");

    unsetenv("ICO_GL_FAKE_NO_EXT");
    gles_probe_run(&first, NULL);
    printf("gles_probe: %s (%.1f ms; key %s)\n", first.line, first.ms, first.key);
    if (first.verdict == ICO_GLES_PROBE_NONE && strstr(first.line, "no libEGL") == NULL &&
        strstr(first.line, "no libGLESv2") == NULL && strstr(first.line, "display") == NULL) {
        CHECK(0, "a host with the libraries gives a context: %s", first.line);
    }
    if (first.verdict == ICO_GLES_PROBE_NONE) {
        printf("gles_probe_test: skipped (%s)\n", first.line);
        return failures ? 1 : 77;
    }
    CHECK(first.verdict == ICO_GLES_PROBE_CAN && first.major == 3 && !first.cached,
          "llvmpipe can run it: %s", first.line);
    CHECK(strncmp(first.line, "can run (OpenGL ES 3.", 21) == 0, "the line: %s", first.line);
    CHECK(first.key[0] != '\0' && strstr(first.key, "driver libraries") != NULL, "a key: %s",
          first.key);

    gles_probe_run(&again, &first);
    printf("gles_probe: from the cache: %s (%.1f ms)\n", again.line, again.ms);
    CHECK(again.cached && again.verdict == first.verdict && strcmp(again.key, first.key) == 0,
          "the same driver: the cache's verdict (%d)", again.cached);

    setenv("ICO_GL_FAKE_NO_EXT", "GL_EXT_clip_control", 1);
    gles_probe_run(&faked, &first);
    printf("gles_probe: clip control faked away: %.200s (%.1f ms)\n", faked.line, faked.ms);
    CHECK(faked.verdict == ICO_GLES_PROBE_CANNOT && !faked.cached &&
              strstr(faked.line, "cannot run") != NULL &&
              strstr(faked.line, "clip control") != NULL,
          "a hard item away: cannot run (%d, cached %d)", faked.verdict, faked.cached);
    CHECK(!listsEs(faked.verdict), "and the row hides OpenGL ES");
    unsetenv("ICO_GL_FAKE_NO_EXT");

    printf("gles_probe_test: %s\n", failures ? "failed" : "ok");
    return failures ? 1 : 0;
}
