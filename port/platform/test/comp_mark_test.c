/*
 * port/platform/test/comp_mark_test.c: the shadow composites' two-pass
 * entry's mark on the install (comp_mark.c, issue 179).
 * A mark is a record of the run before, never a gate (vu_zero_mark.h):
 *   decide  mark_record_check.h's mrc_decide: every stage, every end, the
 *           running version, another and a release's with its commit:
 *           never blocked, the file removed, the record's words
 *   step    mrc_step: every stage after a loss, a crash, a recents close,
 *           an ANR and a clean close: tried again, the file removed, no
 *           block exported, the mark's path and version exported
 * argv[1]: a folder the test may write in (a folder of its own).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "exit_info.h"
#include "fastps_mark.h"
#include "host_fs.h"
#include "last_run.h"
#include "nodiscard_mark.h"
#include "comp_mark.h"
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

static void decide(void)
{
    fails += mrc_decide(comp_mark_decide, "the previous run: shadow composites' two-pass entry: ");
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
    fails += mrc_step(dir, "compspec-mark.txt", "ICO_COMPSPEC", comp_mark_step, prevRun);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("usage: comp_mark_test <folder>\n");
        return 2;
    }
    decide();
    step(argv[1]);
    if (fails) {
        printf("comp_mark_test: %d failures\n", fails);
        return 1;
    }
    printf("comp_mark_test: ok\n");
    return 0;
}
