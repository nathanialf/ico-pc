/* storage_note.c: see storage_note.h. */
#include "storage_note.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ico_thread.h"

#define BLOCK 4096u

/* the next word of *s (up to a space or the line's end) into out, mountinfo's
   octal escapes (\040 a space) undone */
static void word(const char **s, char *out, size_t cap)
{
    const char *p = *s;
    size_t at = 0;

    while (*p == ' ') {
        p++;
    }
    while (*p != '\0' && *p != ' ' && *p != '\n') {
        char c = *p++;

        if (c == '\\' && p[0] >= '0' && p[0] <= '3' && p[1] >= '0' && p[1] <= '7' && p[2] >= '0' &&
            p[2] <= '7') {
            c = (char)((p[0] - '0') * 64 + (p[1] - '0') * 8 + (p[2] - '0'));
            p += 3;
        }
        if (at + 1 < cap) {
            out[at++] = c;
        }
    }
    out[at] = '\0';
    *s = p;
}

bool storage_mount_of(const char *mountinfo, const char *path, StorageMount *out)
{
    size_t best = 0;
    bool have = false;

    /* "36 35 98:0 /root /mount/point options shared:1 - type source super" */
    for (const char *line = mountinfo; line != NULL && *line != '\0';) {
        const char *next = strchr(line, '\n'), *s = line;
        const char *dash = strstr(line, " - ");
        StorageMount m;
        char skip[128];

        next = next != NULL ? next + 1 : NULL;
        if (dash != NULL && (next == NULL || dash < next)) {
            for (int i = 0; i < 4; i++) {
                word(&s, skip, sizeof(skip));
            }
            word(&s, m.at, sizeof(m.at));
            word(&s, m.options, sizeof(m.options));
            s = dash + 3;
            word(&s, m.type, sizeof(m.type));
            word(&s, m.source, sizeof(m.source));
            const size_t n = strcmp(m.at, "/") == 0 ? 0 : strlen(m.at);

            if (strncmp(path, m.at, n) == 0 && (path[n] == '/' || path[n] == '\0') &&
                (!have || n >= best)) {
                *out = m;
                best = n;
                have = true;
            }
        }
        line = next;
    }
    return have;
}

void storage_log_check(StorageLogCheck *c, const void *buf, size_t n)
{
    const unsigned char *b = buf;

    for (size_t i = 0; i < n; i++, c->bytes++) {
        if (b[i] >= 32u || (b[i] >= 9u && b[i] <= 13u) || b[i] == 27u) {
            continue;
        }
        const uint64_t block = c->bytes / BLOCK;

        if (c->bad == 0) {
            c->first = block * BLOCK;
        }
        if (c->bad == 0 || block != c->lastBlock) {
            c->blocks++;
        }
        c->lastBlock = block;
        c->bad++;
    }
}

size_t storage_log_text(const StorageLogCheck *c, const char *name, char *out, size_t cap)
{
    out[0] = '\0';
    if (c->bad < 8u) {
        return 0;
    }
    const int n = snprintf(
        out, cap,
        "the log of the run before (%s, %llu KB) reads back damaged: %llu bytes that no "
        "log line has in %u of its %llu blocks of 4 KB, the first at byte %llu: the card "
        "or its file system loses data",
        name, (unsigned long long)(c->bytes >> 10), (unsigned long long)c->bad, c->blocks,
        (unsigned long long)((c->bytes + BLOCK - 1u) / BLOCK), (unsigned long long)c->first);
    return n > 0 ? (size_t)n : 0u;
}

#if defined(__linux__) && !defined(__ANDROID__)

static char s_log[1024];

static void check_log(void *arg)
{
    static unsigned char buf[65536];
    StorageLogCheck c;
    FILE *f = fopen(s_log, "rb");
    size_t n;
    char text[400];

    (void)arg;
    if (f == NULL) {
        return; /* a first run */
    }
    memset(&c, 0, sizeof(c));
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        storage_log_check(&c, buf, n);
    }
    const bool failed = ferror(f) != 0;

    fclose(f);
    if (failed) {
        fprintf(stderr,
                "ico_pc: storage: the log of the run before cannot be read past byte %llu\n",
                (unsigned long long)c.bytes);
    }
    if (storage_log_text(&c, "ico-pc-previous.log", text, sizeof(text)) > 0) {
        fprintf(stderr, "ico_pc: storage: %s\n", text);
    }
}

void ico_storage_note_start(const char *folder, const char *logsDir)
{
    static char info[65536];
    FILE *f = fopen("/proc/self/mountinfo", "r");
    StorageMount m;

    if (f != NULL) {
        const size_t n = fread(info, 1, sizeof(info) - 1u, f);

        info[n] = '\0';
        fclose(f);
        char *real = realpath(folder, NULL);

        if (storage_mount_of(info, real != NULL ? real : folder, &m)) {
            fprintf(stderr, "ico_pc: storage: %s is on %s (%s at %s; %s)\n", folder, m.type,
                    m.source, m.at, m.options);
        }
        free(real);
    }
    const int n = snprintf(s_log, sizeof(s_log), "%s/ico-pc-previous.log", logsDir);

    if (n > 0 && (size_t)n < sizeof(s_log)) {
        (void)ico_thread_create(check_log, NULL); /* once a run; it ends by itself */
    }
}

#else

void ico_storage_note_start(const char *folder, const char *logsDir)
{
    (void)folder;
    (void)logsDir;
}

#endif
