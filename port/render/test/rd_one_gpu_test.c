/* rd_one_gpu_test.c: one picture on the GPU at a time asked for on the real
 * Vulkan backend (the tests' seam rd__submit_test_one_at_a_time(1), as the
 * device table's ONE_AT_A_TIME asks on Arm's GPUs on Android, row
 * arm-android, which no fake reads on the host), the renderer's own thread
 * started (rd_thread_local_start: the submit thread starts with it), and
 * what the start found printed: whether the rule is in force, and the
 * backend's two facts it needs (RhiLimits.progressRead, slotOverlap).  The
 * submit thread's start line (rd_submit_thread.c) says the same; the script
 * (test/rd_one_gpu.cmake) runs this twice and checks both: on lavapipe as it
 * is (the timeline semaphore) "on", and under ICO_VK_FAKE_API=1.1 (a Vulkan
 * 1.1 driver without timeline semaphores: the fence sync) "asked for by a
 * test's choice ..., not possible on this driver: no timeline semaphore".
 * Exit 0 the start ran, 1 a failure, 77 without a Vulkan device. */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_submit_thread.h"
#include "rd_thread.h"

#define GS_W 512
#define GS_H 448

int main(void)
{
    rd__set_not_implemented_fatal(true);
    rd__submit_test_one_at_a_time(1);
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ORIGINAL;
    st.outputWidth = 640;
    st.outputHeight = 480;
    if (!rd_init(GS_W, GS_H, &st, NULL)) {
        printf("no Vulkan device: skipped\n");
        return 77;
    }
    const bool thread = rd_thread_local_start(RD_THREAD_ON);
    const RhiLimits *l = rhi_limits();
    const bool one = rd_thread_submit_one_at_a_time();
    printf("rd_one_gpu: the renderer's own thread %s; one picture on the GPU at a time in force "
           "%d; the backend's progress read %d, frame slots apart %d\n",
           thread ? "on" : "not started", one ? 1 : 0, l->progressRead ? 1 : 0,
           l->slotOverlap ? 1 : 0);
    fflush(stdout);
    if (thread) {
        rd_thread_local_stop();
    }
    rd_shutdown();
    rd__submit_test_one_at_a_time(-1);
    return thread ? 0 : 1;
}
