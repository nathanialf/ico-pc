/* rd_gpuclock_test: the rc bench's calibration pass, its pure parts (port/render/rd_gpuclock.h):
 * the span of its two stamps and what it takes out of the picture's GPU time and display wait,
 * the GPU clock files' line on a host without kgsl (every file named, absent), and the sample
 * that reads nothing when no file read at the probe. */
#include <stdio.h>
#include <string.h>

#include "rd_gpuclock.h"

static int s_fail;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

static int near(double a, double b)
{
    return a - b < 1e-9 && b - a < 1e-9;
}

int main(void)
{
    /* 1.5 ms between the stamps: taken out of both */
    double gpu = 40.0, wait = 3.0, cal = -1.0;
    CHECK(rd_gpuclock_span(1000000000ull, 1001500000ull, &gpu, &wait, &cal));
    CHECK(near(cal, 1.5) && near(gpu, 38.5) && near(wait, 1.5));
    /* a wait shorter than the span (the stamp landed early): held at 0 */
    gpu = 10.0;
    wait = 0.5;
    CHECK(rd_gpuclock_span(5000000ull, 7000000ull, &gpu, &wait, &cal));
    CHECK(near(cal, 2.0) && near(gpu, 8.0) && near(wait, 0.0));
    /* a stamp missing, or the second before the first: nothing changed */
    gpu = 10.0;
    wait = 1.0;
    cal = -1.0;
    CHECK(!rd_gpuclock_span(0ull, 7000000ull, &gpu, &wait, &cal));
    CHECK(!rd_gpuclock_span(5000000ull, 0ull, &gpu, &wait, &cal));
    CHECK(!rd_gpuclock_span(7000000ull, 5000000ull, &gpu, &wait, &cal));
    CHECK(near(gpu, 10.0) && near(wait, 1.0) && near(cal, -1.0));
    /* the stamps' places: above the pieces, below the pre-pass's stage stamp */
    CHECK(RD_GPUCLOCK_TS0 + 1u == RD_GPUCLOCK_TS1 && RD_GPUCLOCK_TS1 < RHI_MAX_TIMESTAMPS - 1u);

    /* the files' line: every file named; on this host none reads (no kgsl) */
    char line[1600], again[1600];
    const int n = rd_gpuclock_probe_line(line, sizeof(line));
    printf("%s\n", line);
    CHECK(n > 0 && strncmp(line, "rd: GPU clock files from inside the app:", 40) == 0);
    CHECK(strstr(line, "/sys/class/kgsl/kgsl-3d0/gpuclk") != NULL);
    CHECK(strstr(line, "/sys/class/kgsl/kgsl-3d0/devfreq/cur_freq") != NULL);
    CHECK(strstr(line, "/sys/class/kgsl/kgsl-3d0/gpu_busy_percentage") != NULL);
    CHECK(strstr(line, "Android gives an app no API that names the GPU's clock") != NULL);
    (void)rd_gpuclock_probe_line(again, sizeof(again));
    CHECK(strcmp(line, again) == 0); /* read once: the first answer */
    int mhz = 0, busy = 0;
    rd_gpuclock_sample(&mhz, &busy);
    if (strstr(line, "the bench cannot read the clock") != NULL) {
        CHECK(mhz == -1);
    } else {
        CHECK(mhz > 0); /* a host with a readable kgsl clock file */
    }
    if (s_fail) {
        printf("rd_gpuclock_test: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_gpuclock_test: ok\n");
    return 0;
}
