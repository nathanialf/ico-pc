/*
 * port/platform/mem_give_back.c: see mem_give_back.h.
 */
#include "mem_give_back.h"

#include <stdio.h>

#if defined(__linux__) && defined(__GLIBC__)

#include <malloc.h>
#include <time.h>
#include <unistd.h>

static double resident_mb(void)
{
    long pages = 0;
    FILE *f = fopen("/proc/self/statm", "rb");
    if (f != NULL) {
        if (fscanf(f, "%*s %ld", &pages) != 1) {
            pages = 0;
        }
        fclose(f);
    }
    return (double)pages * (double)sysconf(_SC_PAGESIZE) / 1048576.0;
}

void ico_mem_give_back(const char *when)
{
    struct timespec t0, t1;
    const double before = resident_mb();
    clock_gettime(CLOCK_MONOTONIC, &t0);
    (void)malloc_trim(0);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    fprintf(stderr,
            "memory: %s: the process holds %.0f MB, %.0f MB after its freed pages were given back "
            "to the system (%.0f ms)\n",
            when, before, resident_mb(),
            (double)(t1.tv_sec - t0.tv_sec) * 1000.0 + (double)(t1.tv_nsec - t0.tv_nsec) / 1e6);
}

#else

void ico_mem_give_back(const char *when)
{
    (void)when;
}

#endif
