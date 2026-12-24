/*
 * port/platform/linux_clocks.c
 *
 * The clocks and the heat on Linux, one reading a 10 s line
 * (linux_clocks.h).
 */
#include "linux_clocks.h"

#if defined(__linux__) && !defined(__ANDROID__)

#include <dirent.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "gpu_sysfs.h"
#include "ico_thread.h" /* ico_thread_now_ms */
#include "thermal_read.h"

static struct {
    bool scanned;
    char root[256];
    char gpu[64]; /* the GPU's devfreq entry, "" none */
    bool devfreq; /* the devfreq folder opened */
    ThermalZones zones;
    ThermalCpus cpus;
} s_lc;

static void add(char *out, size_t cap, const char *fmt, ...)
{
    const size_t at = strlen(out);
    va_list ap;
    va_start(ap, fmt);
    if (at < cap) {
        (void)vsnprintf(out + at, cap - at, fmt, ap);
    }
    va_end(ap);
}

static void scan(const char *root)
{
    memset(&s_lc, 0, sizeof s_lc);
    s_lc.scanned = true;
    snprintf(s_lc.root, sizeof s_lc.root, "%s", root);
    thermal_zones_scan(root, &s_lc.zones);
    thermal_cpus_scan(root, &s_lc.cpus);
    char dir[320];
    snprintf(dir, sizeof dir, "%s/sys/class/devfreq", root);
    DIR *d = opendir(dir);
    if (d == NULL) {
        return;
    }
    s_lc.devfreq = true;
    int best = 0;
    for (struct dirent *e = readdir(d); e != NULL; e = readdir(d)) {
        const int rank = gpu_sysfs_devfreq_name_rank(e->d_name);
        const size_t len = strlen(e->d_name);
        if (len < sizeof s_lc.gpu &&
            (rank > best || (rank == best && rank > 0 && strcmp(e->d_name, s_lc.gpu) < 0))) {
            best = rank;
            memcpy(s_lc.gpu, e->d_name, len + 1u);
        }
    }
    closedir(d);
}

/* the first number of the GPU's file name; false where it is not readable */
static bool gpuNumber(const char *name, long long *v)
{
    char path[512], buf[64];
    snprintf(path, sizeof path, "%s/sys/class/devfreq/%s/%s", s_lc.root, s_lc.gpu, name);
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    const ssize_t n = read(fd, buf, sizeof buf);
    close(fd);
    return n > 0 && gpu_sysfs_parse(buf, (size_t)n, v);
}

size_t linux_clocks_text(const char *root, char *out, size_t cap)
{
    if (cap == 0u) {
        return 0;
    }
    if (!s_lc.scanned || strcmp(s_lc.root, root) != 0) {
        scan(root);
    }
    snprintf(out, cap, "clocks and heat now: GPU ");
    long long cur = 0, most = 0, load = 0;
    if (s_lc.gpu[0] == '\0') {
        add(out, cap, "clock not readable (%s)",
            s_lc.devfreq ? "no GPU in the system's devfreq list"
                         : "the system has no devfreq list");
    } else if (!gpuNumber("cur_freq", &cur)) {
        add(out, cap, "clock not readable (%s)", s_lc.gpu);
    } else {
        add(out, cap, "%lld MHz", (cur + 500000) / 1000000);
        if (gpuNumber("max_freq", &most)) {
            add(out, cap, " of at most %lld", (most + 500000) / 1000000);
        }
        if (gpuNumber("load", &load)) {
            add(out, cap, ", busy %lld %%", load);
        }
        add(out, cap, " (%s)", s_lc.gpu);
    }
    ThermalSample s;
    thermal_sample_none(&s);
    (void)thermal_sample_read(&s_lc.zones, &s_lc.cpus, &s);
    if (s_lc.cpus.n == 0u) {
        add(out, cap, "; CPU clocks not readable");
    }
    for (unsigned i = 0; i < s_lc.cpus.n; i++) {
        const int a = s_lc.cpus.first[i], b = s_lc.cpus.last[i];
        if (a == b) {
            add(out, cap, "; core %d ", a);
        } else {
            add(out, cap, "; cores %d-%d ", a, b);
        }
        if (s.curMhz[i] <= 0) {
            add(out, cap, "not readable");
            continue;
        }
        add(out, cap, "%d MHz", s.curMhz[i]);
        if (s.maxMhz[i] > 0) {
            add(out, cap, ", allowed %d", s.maxMhz[i]);
        }
        if (s_lc.cpus.hwMaxMhz[i] > 0) {
            add(out, cap, " of %d", s_lc.cpus.hwMaxMhz[i]);
        }
    }
    bool any = false;
    for (unsigned i = 0; i < s_lc.zones.n && i < THERMAL_ZONES_MAX; i++) {
        if (s.zoneC[i] > -100.0) {
            add(out, cap, "%s%s %.1f C", any ? ", " : "; ", s_lc.zones.type[i], s.zoneC[i]);
            any = true;
        }
    }
    if (!any) {
        add(out, cap, "; no temperature readable");
    }
    return strlen(out);
}

void linux_clocks_line(void)
{
    char t[768];
    const double t0 = ico_thread_now_ms();
    if (linux_clocks_text("", t, sizeof t) > 0u) {
        fprintf(stderr, "window: %s (read in %.1f ms)\n", t, ico_thread_now_ms() - t0);
    }
}

#else

size_t linux_clocks_text(const char *root, char *out, size_t cap)
{
    (void)root;
    if (cap > 0u) {
        out[0] = '\0';
    }
    return 0;
}

void linux_clocks_line(void) {}

#endif
