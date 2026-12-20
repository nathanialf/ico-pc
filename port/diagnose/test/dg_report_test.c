/*
 * port/diagnose/test/dg_report_test.c
 *
 * The diagnostic program's report file (dg_report.h), in a folder under the
 * build folder (argv[1]): its name from a time, a second open of the same
 * name refused, every line on the disk as soon as it is written (read back
 * before the end), what a check killed in the middle leaves (the first line
 * says it is not finished, the lines so far are there), the end putting the
 * head before the detail without the first line, a long line whole.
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
    if (failures) {
        printf("dg_report_test: %d failures\n", failures);
        return 1;
    }
    printf("dg_report_test: all passed\n");
    return 0;
}
