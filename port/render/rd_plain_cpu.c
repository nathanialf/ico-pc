/* rd_plain_cpu.c: the plain draw's workers' core, CPU time and clock
 * (rd_plain_cpu.h). */
#include <stdio.h>

#if defined(__linux__) || defined(__APPLE__)
#include <time.h>
#endif
#if defined(__linux__)
/* getcpu by its system call: <sched.h> is the game's own header on this
   library's include path (port/core) */
#include <sys/syscall.h>
#include <unistd.h>
#endif

#include "rd_plain_cpu.h"

int rd_plain_cpu_now(void)
{
#if defined(__linux__) && defined(SYS_getcpu)
    unsigned cpu = 0;
    return syscall(SYS_getcpu, &cpu, NULL, NULL) == 0 ? (int)cpu : -1;
#else
    return -1;
#endif
}

double rd_plain_cpu_thread_ms(void)
{
#if (defined(__linux__) || defined(__APPLE__)) && defined(CLOCK_THREAD_CPUTIME_ID)
    struct timespec t;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t) == 0) {
        return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec * 1e-6;
    }
#endif
    return -1.0;
}

int rd_plain_cpu_mhz(int cpu)
{
#if defined(__linux__)
    if (cpu < 0) {
        return -1;
    }
    char path[96];
    snprintf(path, sizeof(path), "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", cpu);
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return -1;
    }
    long khz = -1;
    if (fscanf(f, "%ld", &khz) != 1) {
        khz = -1;
    }
    fclose(f);
    return khz > 0 ? (int)(khz / 1000) : -1;
#else
    (void)cpu;
    return -1;
#endif
}
