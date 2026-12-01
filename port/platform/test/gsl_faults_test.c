/* gsl_faults_test.c: the GPU driver's fault lines in the app's own system
 * log lines and the previous process's end (port/platform/gsl_faults.c).
 *
 *   scan     lines in the form of a phone's loss (a header, two EPROTO
 *            answers, the snapshot lines between them, two EDEADLK answers,
 *            other tags): 2 recovered at 1.337 and 1.760 s from the first
 *            stamped line, 2 refused at 2.612 s, nothing else; an ioctl of
 *            another kind and another tag's "errno 71" not counted; another
 *            errno on a submission counted apart with its number
 *   midnight a run across midnight keeps its times positive
 *   many     six faults: four times kept, "and 2 more" in the words
 *   none     no fault: its own words, the line count
 *   file     the scan through a file under the folder given; a missing file
 *            -1 with zero counts
 *   gap      the previous process's end: 0.7 s, the /proc entry's three
 *            states, an unknown end's own words
 * CPU only; it writes under the folder given (the build folder). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gsl_faults.h"

static int s_fail;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "gsl_faults_test: %s:%d: %s\n", __FILE__, __LINE__, #c);               \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

static const char k_loss[] =
    "# the app's own system log lines (Android's logcat) of pid 11350, its own tag ico-pc left "
    "out\n"
    "--------- beginning of main\n"
    "12-01 10:18:11.797 11350 11350 E com.defnf.icop: Not starting debugger\n"
    "12-01 10:18:12.598 11350 11388 I AdrenoVK-0: QUALCOMM build          : 85da404\n"
    "12-01 10:18:13.134 11350 11388 W Adreno-GSL: <gsl_ldd_control:553>: ioctl fd 68 code "
    "0xc040094a (IOCTL_KGSL_GPU_COMMAND) failed: errno 71 Protocol error\n"
    "12-01 10:18:13.134 11350 11388 W Adreno-GSL: <log_gpu_snapshot:462>: panel.gpuSnapshotPath "
    "is not set.not generating user snapshot\n"
    "12-01 10:18:13.557 11350 11388 W Adreno-GSL: <gsl_ldd_control:553>: ioctl fd 68 code "
    "0xc040094a (IOCTL_KGSL_GPU_COMMAND) failed: errno 71 Protocol error\n"
    "12-01 10:18:13.559 11350 11371 I OpenGLRenderer: Davey! duration=732ms\n"
    "12-01 10:18:14.409 11350 11388 W Adreno-GSL: <gsl_ldd_control:553>: ioctl fd 68 code "
    "0xc040094a (IOCTL_KGSL_GPU_COMMAND) failed: errno 35 Resource deadlock would occur\n"
    "12-01 10:18:14.409 11350 11388 W Adreno-GSL: <gsl_ldd_control:553>: ioctl fd 68 code "
    "0xc040094a (IOCTL_KGSL_GPU_COMMAND) failed: errno 35 Resource deadlock would occur\n"
    /* not submissions: another ioctl, another tag */
    "12-01 10:18:14.500 11350 11388 W Adreno-GSL: <gsl_ldd_control:553>: ioctl fd 68 code "
    "0xc0080913 (IOCTL_KGSL_GPUOBJ_ALLOC) failed: errno 12 Out of memory\n"
    "12-01 10:18:14.501 11350 11350 W SomeLib: IOCTL_KGSL_GPU_COMMAND failed: errno 71\n";

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    IcoGslFaults g;
    char line[700];

    /* scan */
    ico_gsl_faults_scan(k_loss, strlen(k_loss), &g);
    CHECK(g.recovered == 2 && g.refused == 2 && g.other == 0);
    CHECK(g.recoveredMs[0] == 1337 && g.recoveredMs[1] == 1760 && g.recoveredMs[2] == -1);
    CHECK(g.refusedMs[0] == 2612 && g.refusedMs[1] == 2612);
    CHECK(g.lines == 12);
    ico_gsl_faults_line(&g, line, sizeof line);
    printf("scan: %s\n", line);
    CHECK(strstr(line, "2 GPU faults the kernel driver recovered") != NULL);
    CHECK(strstr(line, " at 1.34, 1.76 s") != NULL);
    CHECK(strstr(line, "2 submissions refused") != NULL && strstr(line, " at 2.61, 2.61 s"));
    CHECK(strstr(line, "0 other failed submissions") != NULL);
    {
        static const char k_other[] =
            "12-01 10:00:00.000 1 2 I x: start\n"
            "12-01 10:00:00.250 1 2 W Adreno-GSL: <gsl_ldd_control:553>: ioctl fd 68 code "
            "0xc040094a (IOCTL_KGSL_GPU_COMMAND) failed: errno 22 Invalid argument\n";
        ico_gsl_faults_scan(k_other, strlen(k_other), &g);
        CHECK(g.other == 1 && g.otherErrno == 22 && g.otherMs[0] == 250 && g.recovered == 0);
    }

    /* midnight */
    {
        static const char k_mid[] =
            "12-01 23:59:59.900 1 2 I x: start\n"
            "12-02 00:00:00.100 1 2 W Adreno-GSL: (IOCTL_KGSL_GPU_COMMAND) failed: errno 71 P\n";
        ico_gsl_faults_scan(k_mid, strlen(k_mid), &g);
        CHECK(g.recovered == 1 && g.recoveredMs[0] == 200);
    }

    /* many */
    {
        char many[1200] = "12-01 10:00:00.000 1 2 I x: start\n";
        for (int i = 1; i <= 6; i++) {
            char l[160];
            snprintf(l, sizeof l,
                     "12-01 10:00:0%d.000 1 2 W Adreno-GSL: (IOCTL_KGSL_GPU_COMMAND) failed: "
                     "errno 71 P\n",
                     i);
            strcat(many, l);
        }
        ico_gsl_faults_scan(many, strlen(many), &g);
        CHECK(g.recovered == 6 && g.recoveredMs[3] == 4000);
        ico_gsl_faults_line(&g, line, sizeof line);
        CHECK(strstr(line, " at 1.00, 2.00, 3.00, 4.00 s and 2 more") != NULL);
    }

    /* none */
    {
        static const char k_none[] = "12-01 10:00:00.000 1 2 I x: start\n"
                                     "12-01 10:00:01.000 1 2 I y: more\n";
        ico_gsl_faults_scan(k_none, strlen(k_none), &g);
        ico_gsl_faults_line(&g, line, sizeof line);
        CHECK(g.recovered == 0 && g.refused == 0 && g.other == 0);
        CHECK(strstr(line, "no GPU fault the kernel driver recovered") != NULL &&
              strstr(line, "in 2 lines") != NULL);
    }

    /* file */
    {
        char path[1100];
        snprintf(path, sizeof path, "%s/gsl_faults_test.txt", dir);
        FILE *f = fopen(path, "wb");
        CHECK(f != NULL);
        if (f != NULL) {
            fputs(k_loss, f);
            fclose(f);
        }
        CHECK(ico_gsl_faults_scan_file(path, &g) == 0 && g.recovered == 2 && g.refused == 2);
        remove(path);
        CHECK(ico_gsl_faults_scan_file(path, &g) == -1 && g.recovered == 0 && g.refused == 0);
    }

    /* gap */
    ico_prev_end_line(4610, 1796149091054LL, 1796149091797LL, 0, line, sizeof line);
    printf("gap: %s\n", line);
    CHECK(strstr(line, "pid 4610) ended 0.7 s before this start") != NULL &&
          strstr(line, "its /proc entry gone") != NULL);
    ico_prev_end_line(4610, 1000LL, 3000LL, 1, line, sizeof line);
    CHECK(strstr(line, "ended 2.0 s") != NULL && strstr(line, "entry still there") != NULL);
    ico_prev_end_line(4610, 1000LL, 3000LL, -1, line, sizeof line);
    CHECK(strstr(line, "entry not looked at") != NULL);
    ico_prev_end_line(4610, 0, 3000LL, 0, line, sizeof line);
    CHECK(strstr(line, "its end's time not known") != NULL);

    if (s_fail == 0) {
        printf("gsl_faults: all passed\n");
    }
    return s_fail ? 1 : 0;
}
