/*
 * port/platform/test/compact_mark_test.c: the index compaction's mark on the
 * install, for its Mali-G52 form (compact_mark.c, issue 179).
 * A mark is a record of the run before, never a gate (vu_zero_mark.h):
 *   decide  mark_record_check.h's mrc_decide: every stage, every end, the
 *           running version, another and a release's with its commit:
 *           never blocked, the file removed, the record's words
 *   step    mrc_step: every stage after a loss, a crash, a recents close,
 *           an ANR and a clean close: tried again, the file removed, no
 *           block exported, the mark's path and version exported
 *   and     issue 179's install after v0.11.16's first start (its five
 *           marks word for word, "clean, after: graphics device lost"): at
 *           v0.11.16 and at v0.11.17 every one tried again, every file
 *           removed, the compaction's line word for word
 * argv[1]: a folder the test may write in (a folder of its own).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "compact_mark.h"
#include "fastps_mark.h"
#include "nodiscard_mark.h"
#include "onepass_mark.h"
#include "exit_info.h"
#include "host_fs.h"
#include "last_run.h"
#include "vu_zero_mark.h"

#include "mark_record_check.h"

static int fails;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

static char s_lines[8192];

static void logLine(const char *line)
{
    strncat(s_lines, line, sizeof s_lines - strlen(s_lines) - 2);
    strcat(s_lines, "\n");
}

/* compact_mark_decide with no other attempt beside it */
static void compactDecide(const char *mark, int endKind, const char *endWords, const char *version,
                          char *out, size_t outSize, char *line, size_t lineSize, int *block)
{
    compact_mark_decide(mark, endKind, endWords, version, VU_ZERO_STAGE_NONE, NULL, out, outSize,
                        line, lineSize, block);
}

static void decide(void)
{
    fails += mrc_decide(compactDecide, "the previous run: index compaction: ");
}

static void writeText(const char *path, const char *text)
{
    FILE *f = ico_fopen(path, "wb");
    CHECK(f != NULL);
    if (f != NULL) {
        fputs(text, f);
        fclose(f);
    }
}

static void readText(const char *path, char *out, size_t size)
{
    out[0] = '\0';
    FILE *f = ico_fopen(path, "rb");
    if (f != NULL) {
        const size_t n = fread(out, 1, size - 1, f);
        out[n] = '\0';
        fclose(f);
    }
}

static void prevRun(const char *path, const char *end)
{
    if (end == NULL) {
        (void)ico_remove(path);
        return;
    }
    const char *values[LAST_RUN_SLOTS] = {NULL};
    values[LAST_RUN_HEADER] = LAST_RUN_FORMAT;
    values[LAST_RUN_END] = end;
    static char text[LAST_RUN_BYTES + 1];
    last_run_text(values, text);
    text[LAST_RUN_BYTES] = '\0';
    writeText(path, text);
}

static void step(const char *dir)
{
    fails += mrc_step(dir, "compact-mark.txt", "ICO_COMPACT", compact_mark_step, prevRun);

    /* issue 179's install after v0.11.16's first start (its report's five
       marks word for word, its end "clean, after: graphics device lost"):
       at that version and at the next each of the five is tried again and
       its file removed, none kept off */
    {
        char act[1024], prev[1024], got[256];
        snprintf(act, sizeof act, "%s/compact_mark_activity.txt", dir);
        snprintf(prev, sizeof prev, "%s/last-run-previous.txt", dir);
        static const char *const names[5] = {"compact-mark.txt", "vu-zero-mark.txt",
                                             "nodiscard-mark.txt", "fastps-mark.txt",
                                             "onepass-mark.txt"};
        static const char *const texts[5] = {"failed v0.11.16 (commit v0.11.15-68-g7164bbdf4e)\n",
                                             "counting v0.11.16 (commit v0.11.15-68-g7164bbdf4e)\n",
                                             "failed v0.11.16 (commit v0.11.15-68-g7164bbdf4e)\n",
                                             "failed v0.11.16 (commit v0.11.15-68-g7164bbdf4e)\n",
                                             "failed v0.11.16 (commit v0.11.15-68-g7164bbdf4e)\n"};
        static const char *const versions[2] = {MRC_V16, MRC_V17};
        for (int v = 0; v < 2; v++) {
            char files[5][1024];
            for (int i = 0; i < 5; i++) {
                snprintf(files[i], sizeof files[i], "%s/%s", dir, names[i]);
                writeText(files[i], texts[i]);
            }
            prevRun(prev, "clean, after: graphics device lost");
            s_lines[0] = '\0';
            CHECK(compact_mark_step(act, versions[v], -1, 0, logLine) == 0);
            CHECK(vu_zero_mark_step(act, versions[v], -1, 0, logLine) == 0);
            CHECK(nodiscard_mark_step(act, versions[v], -1, 0, logLine) == 0);
            CHECK(fastps_mark_step(act, versions[v], -1, 0, logLine) == 0);
            CHECK(onepass_mark_step(act, versions[v], -1, 0, logLine) == 0);
            for (int i = 0; i < 5; i++) {
                readText(files[i], got, sizeof got);
                CHECK(got[0] == '\0');
            }
            CHECK(strstr(s_lines, "off on this install") == NULL);
            CHECK(strstr(s_lines, "index compaction: was refused by its own start-up test (the "
                                  "lists read back, the pictures or the stamps) or turned off in "
                                  "play by a picture whose stamps came back unwritten (v0.11.16 "
                                  "(commit v0.11.15-68-g7164bbdf4e)): a record of that run, not a "
                                  "gate: tried again") != NULL);
            if (fails) {
                printf("%s", s_lines);
            }
        }
    }
}

int main(int argc, char **argv)
{
    decide();
    if (argc >= 2) {
        step(argv[1]);
    } else {
        printf("compact_mark_test: no folder given: the step's checks not run\n");
        fails++;
    }
    printf("compact_mark_test: %s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
