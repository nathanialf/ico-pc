/*
 * port/platform/test/mark_record_check.h: the checks the five attempt-mark
 * tests share (vu_zero_mark_test.c, nodiscard_mark_test.c,
 * fastps_mark_test.c, onepass_mark_test.c, compact_mark_test.c).  A mark is
 * a record of the run before, never a gate (vu_zero_mark.h; issue 179):
 *   decide  every stage (trying, counting, on, failed, blocked, none, a
 *           text not known) at every end kind, with the running version,
 *           another one and a release's version with its commit: never
 *           blocked, the file removed, the line the attempt's head and
 *           VU_ZERO_MARK_RECORD; no mark: "not tried"
 *   step    the start's step on files in the test's folder: every stage
 *           of a mark of the running version (with its commit) after a
 *           lost device, a crash, a close from the recent apps list and a
 *           clean close: 0 returned, the file removed, no <PREFIX>_BLOCK in
 *           the environment, <PREFIX>_MARK and <PREFIX>_VERSION exported,
 *           one line with the record's words; no mark: no line
 * Each function returns the failures it found and prints each one.
 */
#ifndef ICO_TEST_MARK_RECORD_CHECK_H
#define ICO_TEST_MARK_RECORD_CHECK_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "exit_info.h"
#include "host_fs.h"
#include "vu_zero_mark.h"

typedef void (*MarkDecideFn)(const char *mark, int endKind, const char *endWords,
                             const char *version, char *out, size_t outSize, char *line,
                             size_t lineSize, int *block);
typedef int (*MarkStepFn)(const char *act, const char *version, int exitReason, int exitStatus,
                          void (*log)(const char *line));

#define MRC_V16 "v0.11.16 (commit v0.11.15-68-g7164bbdf4e)"
#define MRC_V17 "v0.11.17 (commit v0.11.16-40-gcda1a94df0)"

#define MRC_CHECK(cond, ...)                                                                       \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond);                                 \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            n++;                                                                                   \
        }                                                                                          \
    } while (0)

/* head: the line's start ("the previous run: zero-area cull: ") */
static int mrc_decide(MarkDecideFn fn, const char *head)
{
    static const char *const kMarks[] = {
        "trying v0.11.17",
        "counting v0.11.17\n",
        "on v0.11.17",
        "failed v0.11.17\r\n",
        "blocked v0.11.17",
        "trying",
        "onward",
        "failed v0.11.16 (commit v0.11.15-68-g7164bbdf4e)\n",
        "counting v0.11.16 (commit v0.11.15-68-g7164bbdf4e)\nclipper not-clean v0.11.16 (case 1)\n"};
    static const char *const kVersions[] = {"v0.11.17", "v0.11.18", MRC_V16, MRC_V17};
    int n = 0;
    char out[192], line[1024];
    for (size_t m = 0; m < sizeof kMarks / sizeof kMarks[0]; m++) {
        for (int e = 0; e < VU_ZERO_ENDS; e++) {
            for (size_t v = 0; v < sizeof kVersions / sizeof kVersions[0]; v++) {
                int block = 7;
                snprintf(out, sizeof out, "x");
                fn(kMarks[m], e, "the end", kVersions[v], out, sizeof out, line, sizeof line,
                   &block);
                MRC_CHECK(block == 0 && out[0] == '\0',
                          "mark \"%s\", end %d, version %s: block %d, "
                          "out \"%s\"",
                          kMarks[m], e, kVersions[v], block, out);
                MRC_CHECK(strncmp(line, head, strlen(head)) == 0 &&
                              strstr(line, VU_ZERO_MARK_RECORD) != NULL &&
                              strstr(line, "off on this install") == NULL,
                          "mark \"%s\", end %d: line \"%s\"", kMarks[m], e, line);
            }
        }
    }
    int block = 7;
    fn(NULL, VU_ZERO_END_CRASH, "a crash", "v0.11.17", out, sizeof out, line, sizeof line, &block);
    MRC_CHECK(block == 0 && out[0] == '\0' && strstr(line, "not tried") != NULL, "no mark: %s",
              line);
    return n;
}

static char mrc_lines[4096];

static void mrc_log(const char *line)
{
    strncat(mrc_lines, line, sizeof mrc_lines - strlen(mrc_lines) - 2);
    strcat(mrc_lines, "\n");
}

/* file: the mark's name beside the activity file; prefix: "ICO_VU_ZERO";
   prevRun: the test's own writer of last-run-previous.txt (NULL end:
   none) */
static int mrc_step(const char *dir, const char *file, const char *prefix, MarkStepFn fn,
                    void (*prevRun)(const char *path, const char *end))
{
    static const char *const kStages[] = {"trying", "counting", "on", "failed", "blocked"};

    static const struct {
        const char *end;
        int reason;
    } kEnds[] = {{"graphics device lost", -1},
                 {"crash (signal 11)", -1},
                 {"clean, after: graphics device lost", -1},
                 {"running", EXIT_INFO_REASON_USER_REQUESTED},
                 {"running", EXIT_INFO_REASON_ANR},
                 {"clean", -1}};

    int n = 0;
    char act[1024], prev[1024], mark[1024], env[96], got[256];
    snprintf(act, sizeof act, "%s/mark_record_activity.txt", dir);
    snprintf(prev, sizeof prev, "%s/last-run-previous.txt", dir);
    snprintf(mark, sizeof mark, "%s/%s", dir, file);
    /* no mark: nothing said */
    (void)ico_remove(mark);
    prevRun(prev, "graphics device lost");
    mrc_lines[0] = '\0';
    MRC_CHECK(fn(act, MRC_V17, -1, 0, mrc_log) == 0 && mrc_lines[0] == '\0', "no mark: %s",
              mrc_lines);
    for (size_t s = 0; s < sizeof kStages / sizeof kStages[0]; s++) {
        for (size_t e = 0; e < sizeof kEnds / sizeof kEnds[0]; e++) {
            FILE *f = ico_fopen(mark, "wb");
            MRC_CHECK(f != NULL, "%s not writable", mark);
            if (f == NULL) {
                continue;
            }
            fprintf(f, "%s %s\n", kStages[s], MRC_V17);
            fclose(f);
            prevRun(prev, kEnds[e].end);
            mrc_lines[0] = '\0';
            MRC_CHECK(fn(act, MRC_V17, kEnds[e].reason, 0, mrc_log) == 0, "%s after %s: blocked",
                      kStages[s], kEnds[e].end);
            MRC_CHECK(strstr(mrc_lines, VU_ZERO_MARK_RECORD) != NULL &&
                          strstr(mrc_lines, "off on this install") == NULL,
                      "%s after %s: the line \"%s\"", kStages[s], kEnds[e].end, mrc_lines);
            got[0] = '\0';
            f = ico_fopen(mark, "rb");
            if (f != NULL) {
                const size_t k = fread(got, 1, sizeof got - 1, f);
                got[k] = '\0';
                fclose(f);
            }
            MRC_CHECK(got[0] == '\0', "%s after %s: the file says \"%s\"", kStages[s], kEnds[e].end,
                      got);
            snprintf(env, sizeof env, "%s_BLOCK", prefix);
            MRC_CHECK(getenv(env) == NULL || getenv(env)[0] == '\0', "%s set", env);
            snprintf(env, sizeof env, "%s_MARK", prefix);
            MRC_CHECK(getenv(env) != NULL && strcmp(getenv(env), mark) == 0, "%s", env);
            snprintf(env, sizeof env, "%s_VERSION", prefix);
            MRC_CHECK(getenv(env) != NULL && strcmp(getenv(env), MRC_V17) == 0, "%s", env);
        }
    }
    (void)ico_remove(mark);
    return n;
}

#endif
