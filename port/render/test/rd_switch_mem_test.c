/* rd_switch_mem_test.c: what the process holds over Graphics API switches
 * (issue 243: 1.0 GB grew to 3.0 GB over nine of them).
 *
 *   rd_switch_mem_test <rounds> <backend> [<backend>...]
 *
 * Each step is the switch's own path (window_host.c ico_window_reopen):
 * rhi_create_backend, rd_resume without a window, the start-up pipeline
 * set, rd_suspend, ico_mem_give_back.  Held, at every end of a renderer:
 *   1. nothing of it is left in use: the C library's allocator holds as
 *      much as after the first end, within IN_USE_MB;
 *   2. its freed memory went back to the system: the anonymous resident
 *      memory is under a third of what it was with the renderer up (without
 *      the call it stays at 65 to 95 % on Mesa's software drivers, whose
 *      programs are on the heap, and the next renderer adds to it).
 * The drivers are Mesa's software ones; a hardware driver holds its memory
 * elsewhere and is not judged (SKIP).  glibc only.  77: no device. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../platform/mem_give_back.h"
#include "rd_internal.h"
#include "rhi_start_note.h"

#if defined(__linux__) && defined(__GLIBC__)

#include <malloc.h>

#define IN_USE_MB 3.0

static double anonymousMb(void)
{
    double mb = 0.0;
    char line[256];
    FILE *f = fopen("/proc/self/status", "rb");
    while (f != NULL && fgets(line, sizeof(line), f) != NULL) {
        if (strncmp(line, "RssAnon:", 8) == 0) {
            mb = strtod(line + 8, NULL) / 1024.0;
        }
    }
    if (f != NULL) {
        fclose(f);
    }
    return mb;
}

static double inUseMb(void)
{
    const struct mallinfo2 m = mallinfo2();
    return (double)(m.uordblks + m.hblkhd) / 1048576.0;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        printf("usage: rd_switch_mem_test <rounds> <backend> [<backend>...]\n");
        return 2;
    }
    const int rounds = atoi(argv[1]);
    double firstUse = -1.0;
    int failures = 0;
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ORIGINAL;
    st.aspect = 4.0f / 3.0f;
    st.sceneScale = 1.0f;
    st.outputWidth = 1104;
    st.outputHeight = 828;
    for (int r = 0; r < rounds; r++) {
        for (int i = 2; i < argc; i++) {
            if (!rhi_create_backend(argv[i]) || !rd_resume(&st, NULL)) {
                printf("rd_switch_mem_test: SKIP: no usable device on %s\n", argv[i]);
                return 77;
            }
            if (!rhi_soft_device()) {
                printf("rd_switch_mem_test: SKIP: %s on %s is not a software driver\n", argv[i],
                       rhi_adapter_name());
                rd_shutdown();
                return 77;
            }
            const uint32_t made = rd_precreate_pipelines();
            const double up = anonymousMb(), upUse = inUseMb();
            rd_suspend();
            const double down = anonymousMb();
            ico_mem_give_back("the old renderer ended");
            const double after = anonymousMb(), use = inUseMb();
            printf("round %d, %s: %u pipelines; anonymous %.1f MB up, %.1f its device ended, %.1f "
                   "given back; in use %.1f MB up, %.1f after\n",
                   r, argv[i], (unsigned)made, up, down, after, upUse, use);
            if (firstUse < 0.0) {
                firstUse = use;
            } else if (use > firstUse + IN_USE_MB) {
                printf("FAIL: %.1f MB in use after this end, %.1f after the first: not freed\n",
                       use, firstUse);
                failures++;
            }
            if (after > up / 3.0) {
                printf("FAIL: %.1f of %.1f MB still resident after the renderer's end\n", after,
                       up);
                failures++;
            }
        }
    }
    printf("rd_switch_mem_test: %s\n", failures == 0 ? "ok" : "failed");
    return failures != 0;
}

#else

int main(void)
{
    printf("rd_switch_mem_test: SKIP: not glibc\n");
    return 77;
}

#endif
