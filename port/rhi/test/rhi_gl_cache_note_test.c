/* rhi_gl_cache_note_test.c: the OpenGL start's shader cache line
 * (port/rhi/gl/gl_cache_note.c, issue 233), CPU only: Mesa with no program
 * binary format (its on-disk cache off in the process: the variables named
 * as found; the game's program cache off with it), Mesa with one (on, and
 * the program cache), another driver with formats and without (the
 * program cache on, off), the query not read; the
 * variables in their order with their values or "not set"; a short buffer
 * cut and terminated.  Exit 0 passed, 1 failed. */
#include "gl/gl_cache_note.h"

#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "rhi_gl_cache_note: FAIL %s:%d: ", __FILE__, __LINE__);                \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fprintf(stderr, "\n");                                                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

int main(void)
{
    char out[1024];
    const char *const none[GL_CACHE_NOTE_VARS] = {NULL, NULL, NULL, NULL, NULL};
    const char *const some[GL_CACHE_NOTE_VARS] = {"true", NULL, "/home/p/cache", NULL, "nocache"};

    gl_cache_note(out, sizeof(out), 0, true, none);
    CHECK(strstr(out, "the driver offers 0 program binary formats: Mesa's on-disk shader cache is "
                      "off in this process (MESA_SHADER_CACHE_DISABLE not set, "
                      "MESA_GLSL_CACHE_DISABLE not set, MESA_SHADER_CACHE_DIR not set, "
                      "XDG_CACHE_HOME not set, INTEL_DEBUG not set; else") == out,
          "Mesa, 0 formats, nothing set: %s", out);
    CHECK(strstr(out, "the game's own program cache needs such a format too and is off, so every "
                      "start compiles every shader again") != NULL,
          "its end: %s", out);

    gl_cache_note(out, sizeof(out), 0, true, some);
    CHECK(strstr(out, "(MESA_SHADER_CACHE_DISABLE=true, MESA_GLSL_CACHE_DISABLE not set, "
                      "MESA_SHADER_CACHE_DIR=/home/p/cache, XDG_CACHE_HOME not set, "
                      "INTEL_DEBUG=nocache;") != NULL,
          "the values as found: %s", out);

    gl_cache_note(out, sizeof(out), 1, true, none);
    CHECK(strstr(out, "the driver offers 1 program binary format: Mesa's on-disk shader cache is "
                      "on in this process (") == out &&
              strstr(out, "the game keeps the programs it links in its own program cache as "
                          "well") != NULL,
          "Mesa, 1 format: %s", out);

    gl_cache_note(out, sizeof(out), 2, false, some);
    CHECK(strstr(out, "the driver offers 2 program binary formats; the game keeps the programs "
                      "it links in its own program cache") == out &&
              strstr(out, "MESA_") == NULL,
          "another driver: no Mesa words: %s", out);

    gl_cache_note(out, sizeof(out), 0, false, none);
    CHECK(strstr(out, "the driver offers 0 program binary formats: the game's own program cache "
                      "is off") == out &&
              strstr(out, "MESA_") == NULL,
          "another driver without a format: the program cache off: %s", out);

    gl_cache_note(out, sizeof(out), -1, true, none);
    CHECK(strstr(out, "the driver's program binary formats not read") == out, "not read: %s", out);

    char small[24];
    memset(small, 'x', sizeof(small));
    gl_cache_note(small, sizeof(small), 0, true, none);
    CHECK(strlen(small) == sizeof(small) - 1, "a short buffer cut and terminated (%zu)",
          strlen(small));

    if (failures) {
        printf("rhi_gl_cache_note: %d failure(s)\n", failures);
        return 1;
    }
    printf("rhi_gl_cache_note: ok\n");
    return 0;
}
