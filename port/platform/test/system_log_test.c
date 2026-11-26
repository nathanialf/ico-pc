/* system_log_test.c: the app's own system log lines (port/platform/
 * system_log.c) and Android's end boxes' bug report words
 * (port/platform/bugreport_words.c).
 *
 *   command   the logcat command for a pid: its own pid alone, the dump
 *             and exit (-d), the three buffers, the last lines, the game's
 *             own tag left out; a buffer too small: -1
 *   tail      a stream under the bound copied whole; over it the last bytes
 *             from a line's start (the cut line left out whole), the
 *             lines and the bytes left out counted
 *   save      off Android nothing is read ("not read on this system")
 *   words     appended after a blank line, cut to the box with its NUL;
 *             the end box names the report file or the log, then the words
 * It writes under the folder given (the build folder). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bugreport_words.h"
#include "system_log.h"

static int s_fail;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "system_log_test: %s:%d: %s\n", __FILE__, __LINE__, #c);               \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

/* text through ico_system_log_tail with bound max, into out */
static int tail(const char *dir, const char *text, size_t max, char *out, size_t cap,
                IcoSyslogCopy *st)
{
    char a[1100], b[1100];
    snprintf(a, sizeof a, "%s/system_log_test_in.txt", dir);
    snprintf(b, sizeof b, "%s/system_log_test_out.txt", dir);
    FILE *f = fopen(a, "wb");
    if (f == NULL) {
        return -1;
    }
    fputs(text, f);
    fclose(f);
    FILE *in = fopen(a, "rb"), *o = fopen(b, "wb");
    int r = -1;
    if (in != NULL && o != NULL) {
        r = ico_system_log_tail(in, o, max, st);
    }
    if (in) {
        fclose(in);
    }
    if (o) {
        fclose(o);
    }
    o = fopen(b, "rb");
    size_t n = o ? fread(out, 1, cap - 1, o) : 0;
    out[n] = '\0';
    if (o) {
        fclose(o);
    }
    remove(a);
    remove(b);
    return r;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    char cmd[200];
    CHECK(ico_system_log_command(cmd, sizeof cmd, 4242, 2000) == 0);
    CHECK(strcmp(cmd, "logcat -d -b main,system,crash -v threadtime --pid=4242 -t 2000 ico-pc:S "
                      "'*:V'") == 0);
    CHECK(ico_system_log_command(cmd, 20, 4242, 2000) == -1);

    static const char k_lines[] = "11-26 10:00:00.000  4242  4300 W Adreno-GSL: one\n"
                                  "11-26 10:00:00.001  4242  4300 W Adreno-GSL: two\n"
                                  "11-26 10:00:00.002  4242  4242 F libc    : three\n";
    char out[512];
    IcoSyslogCopy st;
    CHECK(tail(dir, k_lines, 4096, out, sizeof out, &st) == 0);
    CHECK(strcmp(out, k_lines) == 0 && st.lines == 3u && st.cut == 0u &&
          st.bytes == strlen(k_lines));
    /* a bound inside the second line: the third alone */
    const size_t third = strlen("11-26 10:00:00.002  4242  4242 F libc    : three\n");
    CHECK(tail(dir, k_lines, third + 5u, out, sizeof out, &st) == 0);
    CHECK(strcmp(out, "11-26 10:00:00.002  4242  4242 F libc    : three\n") == 0);
    CHECK(st.lines == 1u && st.cut == strlen(k_lines) - third && st.bytes == third);
    /* exactly the last line's bytes: the cut starts at its start */
    CHECK(tail(dir, k_lines, third, out, sizeof out, &st) == 0);
    CHECK(strcmp(out, "11-26 10:00:00.002  4242  4242 F libc    : three\n") == 0 && st.lines == 1u);
    CHECK(tail(dir, "", 64, out, sizeof out, &st) == 0 && out[0] == '\0' && st.bytes == 0u);

    char why[240];
#ifndef __ANDROID__
    CHECK(ico_system_log_save("unused.txt", 4242, &st, why, sizeof why) == -1);
    CHECK(strcmp(why, "not read on this system") == 0 && st.bytes == 0u);
#endif

    char box[64] = "The game stopped.";
    ico_bugreport_words_append(box, sizeof box);
    CHECK(strlen(box) == sizeof box - 1u);
    CHECK(strncmp(box, "The game stopped.\n\nYou can help more by adding", 46) == 0);
    char big[2048];
    ico_bugreport_fatal_text(big, sizeof big, "ICO ran into a problem and has to close.",
                             "report-20261126-100000.zip", "logs/ico-pc.log");
    CHECK(strstr(big, "(this time: report-20261126-100000.zip)") != NULL);
    CHECK(strstr(big, "Take bug report") != NULL && strstr(big, "list of installed apps") != NULL);
    const char *w = strstr(big, "\n\nYou can help more");
    CHECK(w != NULL && strcmp(w + 2, ico_bugreport_words()) == 0);
    ico_bugreport_fatal_text(big, sizeof big, "Stopped.", NULL, "logs/ico-pc.log");
    CHECK(strstr(big, "send the file logs/ico-pc.log with") != NULL);
    char full[8] = "1234567";
    ico_bugreport_words_append(full, sizeof full); /* already full: unchanged */
    CHECK(strcmp(full, "1234567") == 0);
    if (s_fail) {
        fprintf(stderr, "system_log_test: %d failed\n", s_fail);
        return 1;
    }
    printf("system_log_test: all passed (command, tail, save, words)\n");
    return 0;
}
