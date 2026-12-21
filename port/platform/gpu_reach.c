/*
 * port/platform/gpu_reach.c: see gpu_reach.h.
 */
#include "gpu_reach.h"

#include <stddef.h>
#include <string.h>

/* strncasecmp without <strings.h> (this file builds on every platform) */
static int same_nocase(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') {
            x = (char)(x - 'A' + 'a');
        }
        if (y >= 'A' && y <= 'Z') {
            y = (char)(y - 'A' + 'a');
        }
        if (x != y) {
            return 0;
        }
        if (x == '\0') {
            return 1;
        }
    }
    return 1;
}

static int has_word_nocase(const char *text, const char *word)
{
    const size_t n = strlen(word);
    for (const char *p = text; *p != '\0'; p++) {
        if (same_nocase(p, word, n)) {
            return 1;
        }
    }
    return 0;
}

int ico_gpu_reach_of(const char *name)
{
    static const char *const soft[] = {"llvmpipe", "softpipe", "swiftshader",
                                       "lavapipe", "swrast",   "software rasterizer"};
    int isSoft = 0;
    if (name == NULL || name[0] == '\0') {
        return ICO_GPU_REACH_UNKNOWN;
    }
    for (size_t i = 0; i < sizeof soft / sizeof soft[0]; i++) {
        isSoft |= has_word_nocase(name, soft[i]);
    }
    if ((strlen(name) >= 5 && same_nocase(name, "virgl", 5)) ||
        (strlen(name) >= 16 && same_nocase(name, "Virtio-GPU Venus", 16))) {
        return isSoft ? ICO_GPU_REACH_HOST_SOFT : ICO_GPU_REACH_CHIP;
    }
    return isSoft ? ICO_GPU_REACH_PROCESSOR : ICO_GPU_REACH_CHIP;
}

int ico_gpu_reach_reached(int reach)
{
    return reach == ICO_GPU_REACH_CHIP || reach == ICO_GPU_REACH_HOST_SOFT;
}
