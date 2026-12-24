/* play_note.c: see play_note.h. */
#include "play_note.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vmstat_read.h"

void play_skips_note(PlaySkips *s, bool shown, uint64_t nowNs)
{
    s->lastNs = nowNs;
    if (!shown) {
        s->run++;
        s->longest = s->run > s->longest ? s->run : s->longest;
        return;
    }
    if (s->shownNs != 0 && nowNs > s->shownNs && nowNs - s->shownNs > s->gapNs) {
        s->gapNs = nowNs - s->shownNs;
    }
    s->run = 0;
    s->shownNs = nowNs;
}

void play_skips_take(PlaySkips *s, char *out, size_t cap)
{
    out[0] = '\0';
    if (s->run != 0 && s->shownNs != 0 && s->lastNs > s->shownNs &&
        s->lastNs - s->shownNs > s->gapNs) {
        s->gapNs = s->lastNs - s->shownNs; /* the picture that still stands */
    }
    if (s->longest != 0) {
        snprintf(out, cap,
                 "; longest run of frames not presented %u (%.0f ms between two pictures at most)",
                 s->longest, (double)s->gapNs / 1e6);
    }
    s->longest = s->run;
    s->gapNs = 0;
}

bool play_majflt_parse(const char *stat, unsigned long long *out)
{
    /* "pid (name) S ppid pgrp session tty tpgid flags minflt cminflt majflt":
       the name may hold spaces and brackets */
    const char *p = strrchr(stat, ')');

    for (int i = 0; p != NULL && i < 10; i++) {
        p = strchr(p + 1, ' ');
    }
    if (p == NULL || p[1] < '0' || p[1] > '9') {
        return false;
    }
    *out = strtoull(p + 1, NULL, 10);
    return true;
}

void play_game_memory_text(unsigned long long faults, long swapKb, char *out, size_t cap)
{
    if (swapKb < 0) {
        snprintf(out, cap, "; the game: major page faults %llu", faults);
    } else {
        snprintf(out, cap, "; the game: major page faults %llu, %ld MB swapped out", faults,
                 swapKb / 1024);
    }
}

#if defined(__linux__) && !defined(__ANDROID__)

static size_t read_text(const char *path, char *buf, size_t cap)
{
    FILE *f = fopen(path, "r");

    if (f == NULL) {
        return 0;
    }
    const size_t n = fread(buf, 1, cap - 1u, f);

    fclose(f);
    buf[n] = '\0';
    return n;
}

size_t play_memory_events(char *out, size_t cap)
{
    static char buf[16384];
    static VmStat before;
    static bool have;
    static unsigned long long faultsBefore;
    VmStat now;
    unsigned long long faults = 0;
    size_t n = read_text("/proc/vmstat", buf, sizeof(buf));

    out[0] = '\0';
    if (n == 0 || !vmstat_read_parse(buf, n, &now)) {
        return 0;
    }
    const size_t len = have ? vmstat_delta_text(&before, &now, out, cap) : 0;

    before = now;
    if (read_text("/proc/self/stat", buf, sizeof(buf)) > 0 && play_majflt_parse(buf, &faults) &&
        len > 0 && len < cap) {
        const char *swap =
            read_text("/proc/self/status", buf, sizeof(buf)) > 0 ? strstr(buf, "VmSwap:") : NULL;
        const long kb = swap != NULL ? strtol(swap + 7, NULL, 10) : -1;

        play_game_memory_text(faults - faultsBefore, kb, out + len, cap - len);
    }
    faultsBefore = faults;
    have = true;
    return strlen(out);
}

#else

size_t play_memory_events(char *out, size_t cap)
{
    if (cap > 0) {
        out[0] = '\0';
    }
    return 0;
}

#endif
