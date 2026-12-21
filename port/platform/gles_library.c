/*
 * port/platform/gles_library.c: see gles_library.h.
 */
#include "gles_library.h"

#include <stddef.h>
#include <string.h>

#if defined(__linux__) && !defined(__ANDROID__)
#include <dlfcn.h>
#endif

static const char *const k_libs[] = ICO_GLES_LIBRARIES;

const char *ico_gles_library_pick(int (*loads)(const char *name, void *user), void *user)
{
    for (int i = 0; k_libs[i] != NULL; i++) {
        if (loads != NULL && loads(k_libs[i], user)) {
            return k_libs[i];
        }
    }
    return NULL;
}

int ico_gles_library_needs_hint(const char *name)
{
    return name != NULL && strcmp(name, k_libs[0]) != 0;
}

#if defined(__linux__) && !defined(__ANDROID__)
static int system_loads(const char *name, void *user)
{
    void *h = dlopen(name, RTLD_LAZY | RTLD_LOCAL);
    (void)user;
    if (h == NULL) {
        return 0;
    }
    (void)dlclose(h);
    return 1;
}

const char *ico_gles_library_system(void)
{
    return ico_gles_library_pick(system_loads, NULL);
}
#else
const char *ico_gles_library_system(void)
{
    return NULL;
}
#endif
