/*
 * port/platform/linux_clocks.h
 *
 * The GPU's and the CPU's clocks and the heat on Linux (issue 253: a slow
 * handheld, and nothing in its log said at what clocks it ran): one reading
 * at each 10 s line, of files every user may read, no privilege asked for:
 *   /sys/class/devfreq/<the GPU's>/cur_freq, max_freq, load
 *   cpufreq's scaling_cur_freq and scaling_max_freq   (thermal_read.h)
 *   /sys/class/thermal/thermal_zoneN                  (thermal_read.h)
 * What a system does not show is said to be not readable.  Android has its
 * own lines (window_thermal.h, gpu_sysfs.h).
 */
#ifndef ICO_PLATFORM_LINUX_CLOCKS_H
#define ICO_PLATFORM_LINUX_CLOCKS_H

#include <stddef.h>

/* the reading of now under root ("" the system's own folders) as the
   line's text, without "window: ", tookMs < 0 left out; the folders are
   looked through at the first call with a root and kept.  The count
   written */
size_t linux_clocks_text(const char *root, char *out, size_t cap);
/* the 10 s line; nothing on any other system than Linux, nor on Android */
void linux_clocks_line(void);

#endif
