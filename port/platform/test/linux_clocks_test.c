/* linux_clocks_test: the GPU's and the CPU's clocks and the heat on Linux
 * (linux_clocks.h) over trees it writes in the build folder: a handheld
 * with a Mali's devfreq entry beside a memory controller's, one CPU cluster
 * and a CPU zone; its clocks changed between two readings; a system that
 * shows nothing.  Word for word. */
#include <stdio.h>
#include <string.h>

#include "host_fs.h"
#include "linux_clocks.h"

static int failures;

static void put(const char *root, const char *rel, const char *text)
{
    char path[1400];
    snprintf(path, sizeof path, "%s/%s", root, rel);
    for (char *p = path + strlen(root) + 1; *p != '\0'; p++) {
        if (*p == '/') {
            *p = '\0';
            (void)ico_mkdir(path);
            *p = '/';
        }
    }
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        printf("FAIL: %s not written\n", path);
        failures++;
        return;
    }
    fputs(text, f);
    fclose(f);
}

static void want(const char *root, const char *text)
{
    char got[768];
    const size_t n = linux_clocks_text(root, got, sizeof got);
    if (n != strlen(text) || strcmp(got, text) != 0) {
        printf("FAIL: got  \"%s\"\n      want \"%s\"\n", got, text);
        failures++;
    }
}

int main(int argc, char **argv)
{
    char base[200], a[240], b[240];
    snprintf(base, sizeof base, "%s/lct", argc > 1 ? argv[1] : ".");
    (void)ico_remove_tree(base);
    (void)ico_mkdir(base);
    snprintf(a, sizeof a, "%s/a", base);
    snprintf(b, sizeof b, "%s/b", base);
    (void)ico_mkdir(a);
    (void)ico_mkdir(b);
    put(a, "sys/class/devfreq/dmc/cur_freq", "786000000\n");
    put(a, "sys/class/devfreq/ff400000.gpu/cur_freq", "480000000\n");
    put(a, "sys/class/devfreq/ff400000.gpu/max_freq", "520000000\n");
    put(a, "sys/class/devfreq/ff400000.gpu/load", "97@480000000Hz\n");
    put(a, "sys/devices/system/cpu/cpufreq/policy0/related_cpus", "0 1 2 3\n");
    put(a, "sys/devices/system/cpu/cpufreq/policy0/cpuinfo_max_freq", "1512000\n");
    put(a, "sys/devices/system/cpu/cpufreq/policy0/scaling_max_freq", "1296000\n");
    put(a, "sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq", "1296000\n");
    put(a, "sys/class/thermal/thermal_zone0/type", "cpu-thermal\n");
    put(a, "sys/class/thermal/thermal_zone0/temp", "61250\n");
    want(a, "clocks and heat now: GPU 480 MHz of at most 520, busy 97 % (ff400000.gpu); cores 0-3 "
            "1296 MHz, allowed 1296 of 1512; cpu-thermal 61.2 C");
    put(a, "sys/class/devfreq/ff400000.gpu/cur_freq", "200000000\n");
    put(a, "sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq", "408000\n");
    want(a, "clocks and heat now: GPU 200 MHz of at most 520, busy 97 % (ff400000.gpu); cores 0-3 "
            "408 MHz, allowed 1296 of 1512; cpu-thermal 61.2 C");
    want(b, "clocks and heat now: GPU clock not readable (the system has no devfreq list); CPU "
            "clocks not readable; no temperature readable");
    char small[12];
    if (linux_clocks_text(a, small, sizeof small) != 11u || strcmp(small, "clocks and ") != 0) {
        printf("FAIL: a short buffer holds \"%s\"\n", small);
        failures++;
    }
    printf("linux_clocks_test: %d failures\n", failures);
    return failures != 0;
}
