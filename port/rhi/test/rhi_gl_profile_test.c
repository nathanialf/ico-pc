/* rhi_gl_profile_test.c: the OpenGL library's OpenGL ES profile through the
 * real dispatcher (port/rhi/rhi_backend.c) and library (port/rhi/gl),
 * without a context: built where the build lists OpenGL ES (Linux,
 * Android), run on the build host (ctest rhi_gl_profile).
 *
 *  - "opengles" is listed last; "gles" selects it and the library's
 *    rhi_backend answers RHI_BACKEND_OPENGL_ES ("OpenGL ES");
 *  - its rhi_init goes as far as the window for its context: on SDL's
 *    dummy video driver (SDL_VIDEO_DRIVER=dummy, set here: no OpenGL) it
 *    fails there, naming the driver ("headless: no hidden window for the
 *    context on SDL's dummy driver", gl_device.c), without the refusal of
 *    the build before the ES device code ("OpenGL ES: not started: this
 *    build has no OpenGL ES device code yet"), and the failed-start box's
 *    note is OpenGL ES's;
 *  - "opengl" selects the desktop profile again (RHI_BACKEND_OPENGL), no
 *    rhi_init needed.
 *
 * Prints `rhi_gl_profile_test: ok` and exits 0, or names each failure and
 * exits 1. */
#include "rhi.h"
#include "rhi_start_note.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(_WIN32)
#include <fcntl.h>
#include <unistd.h>
#endif

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            s_fail++;                                                                              \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

/* the line of the build before the ES device code: never again */
#define OLD_REFUSAL "OpenGL ES: not started"
#define NO_WINDOW "rhi_gl: headless: no hidden window for the context on SDL's dummy driver"

/* rhi_init with stderr caught into out (cap bytes, NUL-terminated); "" where
   it cannot be caught (Windows: the test is built there, not run) */
static bool initCaught(char *out, size_t cap)
{
    out[0] = '\0';
#if defined(_WIN32)
    return rhi_init(NULL);
#else
    int p[2];
    fflush(stderr);
    const int saved = dup(2);
    if (saved < 0 || pipe(p) != 0) {
        return rhi_init(NULL);
    }
    dup2(p[1], 2);
    const bool up = rhi_init(NULL);
    fflush(stderr);
    dup2(saved, 2);
    close(saved);
    close(p[1]);
    size_t n = 0;
    for (ssize_t k; n + 1 < cap && (k = read(p[0], out + n, cap - 1 - n)) > 0;) {
        n += (size_t)k;
    }
    out[n] = '\0';
    close(p[0]);
    fputs(out, stderr); /* the log keeps what the run said */
    return up;
#endif
}

int main(void)
{
    /* no OpenGL anywhere: the start fails at its window (the environment
       outranks the backend's own "offscreen" hint) */
#if defined(_WIN32)
    _putenv("SDL_VIDEO_DRIVER=dummy");
#else
    setenv("SDL_VIDEO_DRIVER", "dummy", 1);
#endif
    uint32_t n = 0;
    while (rhi_backend_name(n) != NULL) {
        n++;
    }
    CHECK(n >= 1 && strcmp(rhi_backend_name(n - 1), "opengles") == 0,
          "OpenGL ES is not the last name listed (%s)", n ? rhi_backend_name(n - 1) : "none");

    CHECK(rhi_create_backend("gles"), "\"gles\" was refused");
    CHECK(rhi_backend() == RHI_BACKEND_OPENGL_ES, "the kind is %s",
          rhi_backend_kind_name(rhi_backend()));
    CHECK(strcmp(rhi_backend_kind_name(rhi_backend()), "OpenGL ES") == 0, "the name is %s",
          rhi_backend_kind_name(rhi_backend()));

    rhi_start_note_reset();
    char said[1024];
    CHECK(!initCaught(said, sizeof said), "OpenGL ES started on SDL's dummy driver");
#if !defined(_WIN32)
    CHECK(strstr(said, OLD_REFUSAL) == NULL,
          "the refusal of the build before the ES device code: "
          "\"%s\"",
          said);
    CHECK(strstr(said, NO_WINDOW) != NULL, "the window line is missing: \"%s\"", said);
#endif
    CHECK(rhi_start_note_has("opengles"), "no note for OpenGL ES's start");

    CHECK(rhi_create_backend("opengl"), "\"opengl\" was refused after the ES start");
    CHECK(rhi_backend() == RHI_BACKEND_OPENGL, "OpenGL's kind is %s",
          rhi_backend_kind_name(rhi_backend()));
    CHECK(rhi_create_backend("OpenGLES") && rhi_backend() == RHI_BACKEND_OPENGL_ES,
          "\"OpenGLES\": %s", rhi_backend_kind_name(rhi_backend()));

    if (s_fail) {
        printf("rhi_gl_profile_test: %d failure(s)\n", s_fail);
        return 1;
    }
    printf("rhi_gl_profile_test: ok\n");
    return 0;
}
