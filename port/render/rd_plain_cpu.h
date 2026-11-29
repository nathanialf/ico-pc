/* rd_plain_cpu.h: what the plain draw's workers report about where they ran
 * (rd_plain_draw.c's line): the core the calling thread is on, its own CPU
 * time, a core's clock.  Each answers "unknown" (-1) where the host has no
 * way to tell (the core and the clock: Linux and Android alone; the CPU
 * time: POSIX hosts). */
#ifndef PORT_RENDER_RD_PLAIN_CPU_H
#define PORT_RENDER_RD_PLAIN_CPU_H

#ifdef __cplusplus
extern "C" {
#endif

/* the core the calling thread runs on now, -1 unknown */
int rd_plain_cpu_now(void);
/* the calling thread's own CPU time in ms (monotonic, origin arbitrary), a
   negative value unknown */
double rd_plain_cpu_thread_ms(void);
/* core cpu's clock now in MHz (cpufreq scaling_cur_freq), -1 unknown */
int rd_plain_cpu_mhz(int cpu);

#ifdef __cplusplus
}
#endif

#endif /* PORT_RENDER_RD_PLAIN_CPU_H */
