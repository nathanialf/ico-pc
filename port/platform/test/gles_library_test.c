/*
 * port/platform/test/gles_library_test.c
 *
 * The OpenGL ES library's choice (gles_library.h) over made-up systems:
 *  - SDL's own library loads: it is the pick and SDL is not told
 *  - it does not (ChromeOS's Linux without libgles2): the next that loads
 *    is, in the list's order (the unversioned name, glvnd's OpenGL
 *    library, the desktop library, EGL's own), and SDL is told
 *  - nothing loads: no pick, nothing told
 *  - the list's order is the header's, SDL's own first
 */
#include <stdio.h>
#include <string.h>

#include "../gles_library.h"

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* user: the names that load, comma separated */
static int loads(const char *name, void *user)
{
    const char *have = (const char *)user;
    const size_t n = strlen(name);
    for (const char *p = have; *p != '\0';) {
        const size_t len = strcspn(p, ",");
        if (len == n && strncmp(p, name, n) == 0) {
            return 1;
        }
        p += len;
        if (*p == ',') {
            p++;
        }
    }
    return 0;
}

static const char *pick(const char *have)
{
    static char h[200];
    snprintf(h, sizeof h, "%s", have);
    return ico_gles_library_pick(loads, h);
}

int main(void)
{
    static const char *const order[] = ICO_GLES_LIBRARIES;
    const char *p;

    CHECK(strcmp(order[0], "libGLESv2.so.2") == 0, "SDL's own is first: %s", order[0]);
    p = pick("libEGL.so.1,libGL.so.1,libOpenGL.so.0,libGLESv2.so.2");
    CHECK(p != NULL && strcmp(p, "libGLESv2.so.2") == 0, "%s", p != NULL ? p : "none");
    CHECK(ico_gles_library_needs_hint(p) == 0, "SDL's own needs no hint");
    /* Mesa and glvnd without the OpenGL ES package */
    p = pick("libEGL.so.1,libGL.so.1,libOpenGL.so.0");
    CHECK(p != NULL && strcmp(p, "libOpenGL.so.0") == 0, "%s", p != NULL ? p : "none");
    CHECK(ico_gles_library_needs_hint(p) == 1, "another one is named to SDL");
    p = pick("libEGL.so.1,libGL.so.1,libGLESv2.so");
    CHECK(p != NULL && strcmp(p, "libGLESv2.so") == 0, "%s", p != NULL ? p : "none");
    p = pick("libEGL.so.1,libGL.so.1");
    CHECK(p != NULL && strcmp(p, "libGL.so.1") == 0, "%s", p != NULL ? p : "none");
    p = pick("libEGL.so.1");
    CHECK(p != NULL && strcmp(p, "libEGL.so.1") == 0, "%s", p != NULL ? p : "none");
    CHECK(ico_gles_library_needs_hint(p) == 1, "EGL's own is named");
    p = pick("libvulkan.so.1");
    CHECK(p == NULL, "nothing loads: no pick");
    CHECK(ico_gles_library_needs_hint(NULL) == 0, "no pick: nothing told");
    CHECK(ico_gles_library_pick(NULL, NULL) == NULL, "no asker: no pick");
    if (failures != 0) {
        printf("gles_library_test: %d failure(s)\n", failures);
        return 1;
    }
    printf("gles_library_test: all passed\n");
    return 0;
}
