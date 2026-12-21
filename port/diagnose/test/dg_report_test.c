/*
 * port/diagnose/test/dg_report_test.c
 *
 * The diagnostic program's report file (dg_report.h), in a folder under the
 * build folder (argv[1]): its name from a time, a second open of the same
 * name refused, every line on the disk as soon as it is written (read back
 * before the end), what a check killed in the middle leaves (the first line
 * says it is not finished, the lines so far are there), the end putting the
 * head before the detail without the first line, a long line whole.
 *
 * And what the report must not carry, over made-up lines: a journal line
 * loses its host field (a plain name, one with dots and dashes, a line that
 * has none), the home folder's path becomes "~" in a line and in the file,
 * the user's own name in the user database's answers becomes "this user".
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* pipe2, CPU_COUNT, dladdr, nftw's FTW_DEPTH, setenv */
#endif
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "dg_report.h"

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    char *buf;
    long n;
    if (f == NULL) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = malloc((size_t)n + 1);
    if (buf != NULL) {
        buf[fread(buf, 1, (size_t)n, f)] = '\0';
    }
    fclose(f);
    return buf;
}

static void test_private(const char *dir)
{
    /* journalctl -o short-iso's lines (made up): the stamp, the host, the
       program, the text */
    static const struct {
        const char *in, *out;
        int cut;
    } k_journal[] = {
        {"2026-12-20T18:03:47-08:00 Reach systemd[97]: Started sommelier@0.service - Parent "
         "sommelier listening on socket wayland-0.",
         "2026-12-20T18:03:47-08:00 systemd[97]: Started sommelier@0.service - Parent sommelier "
         "listening on socket wayland-0.",
         1},
        {"2026-12-20T18:03:48+0100 anns-chromebook.home-1.example sommelier[212]: host name: x",
         "2026-12-20T18:03:48+0100 sommelier[212]: host name: x", 1},
        {"2026-12-21T02:03:48+00:00 penguin sommelier-x[9]: a: b c", /* only the host goes */
         "2026-12-21T02:03:48+00:00 sommelier-x[9]: a: b c", 1},
        /* no host field: left whole */
        {"-- No entries --", "-- No entries --", 0},
        {"-- Boot 3f2a9c0d1e5b4a7788990011aabbccdd --",
         "-- Boot 3f2a9c0d1e5b4a7788990011aabbccdd --", 0},
        {"2026-12-20T18:03:47-08:00 systemd[97]: Started sommelier@0.service",
         "2026-12-20T18:03:47-08:00 systemd[97]: Started sommelier@0.service", 0},
        {"    a message's second line with 2026-12-20T18:03:47 Reach in it",
         "    a message's second line with 2026-12-20T18:03:47 Reach in it", 0},
        {"2026-12-20 18:03:47 Reach systemd[97]: another format's stamp",
         "2026-12-20 18:03:47 Reach systemd[97]: another format's stamp", 0},
        {"", "", 0},
        {"2026-12-20T18:03:47-08:00", "2026-12-20T18:03:47-08:00", 0},
        /* a stamp and one word that is not a program's field: it goes */
        {"2026-12-20T18:03:47-08:00 Reach", "2026-12-20T18:03:47-08:00 ", 1},
    };

    char line[512];
    for (size_t i = 0; i < sizeof k_journal / sizeof k_journal[0]; i++) {
        snprintf(line, sizeof line, "%s", k_journal[i].in);
        const int cut = dg_journal_cut_host(line);
        CHECK(cut == k_journal[i].cut && strcmp(line, k_journal[i].out) == 0,
              "journal line %zu: cut %d: [%s]", i, cut, line);
        CHECK(k_journal[i].cut == 0 ||
                  (strstr(line, "Reach") == NULL && strstr(line, "anns-chromebook") == NULL &&
                   strstr(line, "penguin") == NULL),
              "the host is gone: [%s]", line);
    }

    /* the home folder's path */
    snprintf(line, sizeof line,
             "lib: libvulkan.so.1: /home/ann/.local/lib/libvulkan.so.1.4.309 (and /home/ann, "
             "/home/anna/x, /home/ann-b, \"/home/ann\"), not in /home/ann.");
    CHECK(dg_home_cut(line, "/home/ann") == 4, "four mentions cut");
    CHECK(strcmp(line, "lib: libvulkan.so.1: ~/.local/lib/libvulkan.so.1.4.309 (and ~, "
                       "/home/anna/x, /home/ann-b, \"~\"), not in ~.") == 0,
          "[%s]", line);
    snprintf(line, sizeof line, "cache /home/ann/.cache/mesa");
    CHECK(dg_home_cut(line, "/home/ann/") == 1 && strcmp(line, "cache ~/.cache/mesa") == 0,
          "a home with a slash at its end: [%s]", line);
    snprintf(line, sizeof line, "/usr/lib/x86_64-linux-gnu/libX11.so.6.4.0");
    CHECK(dg_home_cut(line, "/") == 0 && dg_home_cut(line, "") == 0 &&
              dg_home_cut(line, NULL) == 0 && dg_home_cut(line, "home") == 0 &&
              strcmp(line, "/usr/lib/x86_64-linux-gnu/libX11.so.6.4.0") == 0,
          "no home to cut: [%s]", line);

    /* the user's own name from the user database */
    CHECK(strcmp(dg_name_shown("ann", "ann", "this user"), "this user") == 0 &&
              strcmp(dg_name_shown("root", "ann", "this user"), "root") == 0 &&
              strcmp(dg_name_shown("render", "", "this user"), "render") == 0 &&
              strcmp(dg_name_shown("", "", "this user"), "") == 0 &&
              strcmp(dg_name_shown("ann", NULL, "this user"), "ann") == 0,
          "the user's own name");

    /* in the file: every line written after dg_report_hide_home, the head
       put on top included */
    {
        DgReport r;
        char path[1200], *text;
        snprintf(path, sizeof path, "%s/private.txt", dir);
        (void)unlink(path);
        CHECK(dg_report_open(&r, dir, "private.txt") == 0, "open: %s", strerror(errno));
        dg_report_hide_home(&r, "/home/ann");
        dg_report_line(&r, "   | MESA: error: cache in /home/ann/.cache/mesa_shader_cache");
        dg_report_put(&r, "lib: libGL.so.1: /usr/lib/libGL.so.1.7.0\n");
        CHECK(dg_report_finish(&r, "head /home/ann/x") == 0, "finish");
        text = slurp(path);
        CHECK(text != NULL && strstr(text, "/home/ann") == NULL &&
                  strstr(text, "head ~/x\n") != NULL &&
                  strstr(text, "   | MESA: error: cache in ~/.cache/mesa_shader_cache\n") != NULL &&
                  strstr(text, "lib: libGL.so.1: /usr/lib/libGL.so.1.7.0\n") != NULL,
              "no home path in the file: [%s]", text ? text : "");
        free(text);
    }
}

int main(int argc, char **argv)
{
    char dir[1024], name[96], *text;
    struct tm tm;
    DgReport r;
    if (argc < 2) {
        printf("usage: dg_report_test <build folder>\n");
        return 2;
    }
    snprintf(dir, sizeof dir, "%s/dg_report_test.d", argv[1]);
    (void)mkdir(dir, 0755);

    memset(&tm, 0, sizeof tm);
    tm.tm_year = 2026 - 1900;
    tm.tm_mon = 11;
    tm.tm_mday = 20;
    tm.tm_hour = 7;
    tm.tm_min = 5;
    tm.tm_sec = 9;
    (void)dg_report_name(&tm, name, sizeof name);
    CHECK(strcmp(name, "ico-pc-diagnose-report-20261220-070509.txt") == 0, "name %s", name);

    /* a fresh file each run of the test */
    {
        char path[1200];
        snprintf(path, sizeof path, "%s/%s", dir, name);
        (void)unlink(path);
        snprintf(path, sizeof path, "%s/killed.txt", dir);
        (void)unlink(path);
    }
    CHECK(dg_report_open(&r, dir, name) == 0, "open: %s", strerror(errno));
    {
        DgReport twice;
        CHECK(dg_report_open(&twice, dir, name) != 0 && errno == EEXIST,
              "a second open of the same report is refused");
    }
    dg_report_section(&r, "A. The system");
    dg_report_line(&r, "kernel: %s", "6.6.99");
    dg_report_put(&r, "processor: Celeron N4500\n");
    /* on the disk at once, before any end */
    text = slurp(r.path);
    CHECK(text != NULL &&
              strncmp(text, DG_REPORT_UNFINISHED "\n", strlen(DG_REPORT_UNFINISHED) + 1) == 0,
          "the first line while running");
    CHECK(text != NULL &&
              strstr(text, "\n\n== A. The system\nkernel: 6.6.99\nprocessor: Celeron N4500\n") !=
                  NULL,
          "lines written as they go: [%s]", text ? text : "");
    free(text);
    {
        /* a line longer than the formatting buffer, whole */
        char big[9000];
        memset(big, 'x', sizeof big - 1);
        big[sizeof big - 1] = '\0';
        dg_report_line(&r, "long %s end", big);
    }
    CHECK(dg_report_finish(&r, "ICO PC diagnostic report\n== Summary\nUse: Vulkan") == 0, "finish");
    CHECK(r.fd < 0, "closed by the end");
    text = slurp(r.path);
    CHECK(text != NULL &&
              strncmp(text,
                      "ICO PC diagnostic report\n== Summary\nUse: Vulkan\n\n== A. The system\n",
                      66) == 0,
          "the head before the detail: [%.120s]", text ? text : "");
    CHECK(text != NULL && strstr(text, "NOT FINISHED") == NULL, "the running line is gone");
    CHECK(text != NULL && strstr(text, "xxxxxxxx end\n") != NULL, "the long line whole");
    free(text);
    {
        char tmp[1200];
        struct stat st;
        snprintf(tmp, sizeof tmp, "%s.new", r.path);
        CHECK(stat(tmp, &st) != 0, "no file left beside it");
    }

    /* a check killed after its second line: what it wrote is there */
    {
        const pid_t pid = fork();
        if (pid == 0) {
            DgReport k;
            if (dg_report_open(&k, dir, "killed.txt") != 0) {
                _exit(3);
            }
            dg_report_line(&k, "first");
            dg_report_line(&k, "second");
            dg_report_sync(&k);
            raise(9);
            _exit(4);
        }
        int status = 0;
        (void)waitpid(pid, &status, 0);
        CHECK(WIFSIGNALED(status), "the writer was killed (status %d)", status);
        char path[1200];
        snprintf(path, sizeof path, "%s/killed.txt", dir);
        text = slurp(path);
        CHECK(text != NULL && strstr(text, "NOT FINISHED") != NULL &&
                  strstr(text, "\nfirst\nsecond\n") != NULL,
              "a killed check's report: [%s]", text ? text : "");
        free(text);
    }
    test_private(dir);
    if (failures) {
        printf("dg_report_test: %d failures\n", failures);
        return 1;
    }
    printf("dg_report_test: all passed\n");
    return 0;
}
