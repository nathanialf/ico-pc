/* asan_keep_driver.h: a test's leak check with the graphics driver kept mapped.
 *
 * Mesa's software Vulkan driver holds tables for the life of the process in
 * its own static variables (its heap for generated code, u_mm.c under
 * rtasm_exec_malloc: two objects of 56 bytes; the processor's description,
 * get_cpu_topology in u_cpu_detect.c: 128 bytes).  The Vulkan loader unloads
 * the driver inside vkDestroyInstance, the variables go with it, and
 * LeakSanitizer at the exit reports the tables as leaked (CI run 51775412751,
 * rd_next_frame).  asan_keep_driver() marks every library loaded at the call
 * as not to be unloaded, so the check still sees the variables.  The check
 * stays on: a block that nothing points at is reported as before.
 *
 * Call it once the renderer is up.  Nothing outside an AddressSanitizer build
 * on Linux.  _GNU_SOURCE before the first include (dl_iterate_phdr). */
#ifndef ASAN_KEEP_DRIVER_H
#define ASAN_KEEP_DRIVER_H

#if defined(__SANITIZE_ADDRESS__)
#define ASAN_KEEP_DRIVER 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define ASAN_KEEP_DRIVER 1
#endif
#endif

#if defined(ASAN_KEEP_DRIVER) && defined(__linux__) && !defined(__ANDROID__)
#include <dlfcn.h>
#include <link.h>
#include <stddef.h>
#include <stdio.h>

typedef struct {
    char name[256][512];
    int n;
} AsanLibs;

static int asanLibName(struct dl_phdr_info *info, size_t size, void *arg)
{
    AsanLibs *l = arg;
    (void)size;
    if (info->dlpi_name && info->dlpi_name[0] == '/' && l->n < 256) {
        snprintf(l->name[l->n++], sizeof(l->name[0]), "%s", info->dlpi_name);
    }
    return 0;
}

static void asan_keep_driver(void)
{
    /* the names first: no dlopen inside dl_iterate_phdr, which holds the
       loader's lock */
    static AsanLibs libs;
    libs.n = 0;
    dl_iterate_phdr(asanLibName, &libs);
    for (int i = 0; i < libs.n; i++) {
        void *h = dlopen(libs.name[i], RTLD_LAZY | RTLD_NOLOAD | RTLD_NODELETE);
        if (h) {
            dlclose(h); /* the mark stays */
        }
    }
}
#else
static inline void asan_keep_driver(void) {}
#endif

#endif
