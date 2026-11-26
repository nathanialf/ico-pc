/*
 * port/platform/test/vu_zero_mark_test.c: the zero-area cull's mark on the
 * install (vu_zero_mark.c, issue 179).
 * A mark is a record of the run before, never a gate (vu_zero_mark.h):
 *   ends    the end kind from last-run.txt's end and Android's record: our
 *           own end first ("clean, after: <end>" is that end), then the
 *           record (REASON_SIGNALED with SIGKILL apart from other signals),
 *           no evidence; the words of every kind
 *   table   every stage against every end kind (vu_zero_mark_blocks, the
 *           rate card's start rule, printed)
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

static void ends(void)
{
    /* our own end mark first, whatever Android's record says */
    CHECK(vu_zero_mark_end_kind(LAST_RUN_END_CLEAN, "clean", EXIT_INFO_REASON_CRASH, 0) ==
          VU_ZERO_END_CLEAN);
    CHECK(vu_zero_mark_end_kind(LAST_RUN_END_CRASH, "crash (signal 11)",
                                EXIT_INFO_REASON_USER_REQUESTED, 0) == VU_ZERO_END_CRASH);
    CHECK(vu_zero_mark_end_kind(LAST_RUN_END_LOSS, "graphics device lost", -1, 0) ==
          VU_ZERO_END_LOSS);
    CHECK(vu_zero_mark_end_kind(LAST_RUN_END_HANG, "the graphics driver stopped responding", -1,
                                0) == VU_ZERO_END_HANG);
    CHECK(vu_zero_mark_end_kind(LAST_RUN_END_WATCHDOG, "the watchdog: x", -1, 0) ==
          VU_ZERO_END_WATCHDOG);
    /* a clean close after a bad end (last_run_end_clean: "clean, after: ") */
    CHECK(vu_zero_mark_end_kind(LAST_RUN_END_CLEAN, "clean, after: graphics device lost", -1, 0) ==
          VU_ZERO_END_LOSS);
    CHECK(vu_zero_mark_end_kind(LAST_RUN_END_CLEAN,
                                "clean, after: the graphics driver stopped responding (a GPU "
                                "hang)",
                                -1, 0) == VU_ZERO_END_HANG);
    CHECK(vu_zero_mark_end_kind(LAST_RUN_END_CLEAN, "clean, after: the watchdog: the game thread",
                                -1, 0) == VU_ZERO_END_WATCHDOG);
    CHECK(vu_zero_mark_end_kind(LAST_RUN_END_CLEAN, "clean, after: crash (signal 6)", -1, 0) ==
          VU_ZERO_END_CRASH);
    CHECK(vu_zero_mark_end_kind(LAST_RUN_END_CLEAN, NULL, -1, 0) == VU_ZERO_END_CLEAN);

    /* no end written: Android's record */
    static const struct {
        int reason, status, kind;
    } kRec[] = {
        {EXIT_INFO_REASON_CRASH, 0, VU_ZERO_END_A_CRASH},
        {EXIT_INFO_REASON_CRASH_NATIVE, 11, VU_ZERO_END_A_CRASH},
        {EXIT_INFO_REASON_ANR, 0, VU_ZERO_END_A_ANR},
        {EXIT_INFO_REASON_SIGNALED, 11, VU_ZERO_END_A_SIGNAL},
        {EXIT_INFO_REASON_SIGNALED, 6, VU_ZERO_END_A_SIGNAL},
        {EXIT_INFO_REASON_SIGNALED, 9, VU_ZERO_END_A_KILLED},
        {EXIT_INFO_REASON_USER_REQUESTED, 0, VU_ZERO_END_A_USER},
        {EXIT_INFO_REASON_USER_STOPPED, 0, VU_ZERO_END_A_USER},
        {EXIT_INFO_REASON_LOW_MEMORY, 0, VU_ZERO_END_A_SYSTEM},
        {EXIT_INFO_REASON_EXCESSIVE_RESOURCE_USAGE, 0, VU_ZERO_END_A_SYSTEM},
        {EXIT_INFO_REASON_FREEZER, 0, VU_ZERO_END_A_SYSTEM},
        {EXIT_INFO_REASON_PERMISSION_CHANGE, 0, VU_ZERO_END_A_SYSTEM},
        {EXIT_INFO_REASON_DEPENDENCY_DIED, 0, VU_ZERO_END_A_SYSTEM},
        {EXIT_INFO_REASON_INITIALIZATION_FAILURE, 0, VU_ZERO_END_A_SYSTEM},
        {EXIT_INFO_REASON_OTHER, 0, VU_ZERO_END_A_SYSTEM},
        {EXIT_INFO_REASON_PACKAGE_UPDATED, 0, VU_ZERO_END_A_UPDATE},
        {EXIT_INFO_REASON_PACKAGE_STATE_CHANGE, 0, VU_ZERO_END_A_UPDATE},
        {EXIT_INFO_REASON_EXIT_SELF, 0, VU_ZERO_END_A_SELF},
        {EXIT_INFO_REASON_UNKNOWN, 0, VU_ZERO_END_NONE},
        {99, 0, VU_ZERO_END_NONE},
        {-1, 0, VU_ZERO_END_NONE},
    };

    for (size_t i = 0; i < sizeof kRec / sizeof kRec[0]; i++) {
        CHECK(vu_zero_mark_end_kind(LAST_RUN_END_RUNNING, "running", kRec[i].reason,
                                    kRec[i].status) == kRec[i].kind);
        CHECK(vu_zero_mark_end_kind(-1, NULL, kRec[i].reason, kRec[i].status) == kRec[i].kind);
        CHECK(vu_zero_mark_end_kind(LAST_RUN_END_UNKNOWN, "?", kRec[i].reason, kRec[i].status) ==
              kRec[i].kind);
    }
    char w[160];
    vu_zero_mark_end_words(VU_ZERO_END_A_USER, EXIT_INFO_REASON_USER_REQUESTED, 0, w, sizeof w);
    CHECK(strcmp(w, "Android: closed from the recent apps list or with Force stop "
                    "(REASON_USER_REQUESTED)") == 0);
    vu_zero_mark_end_words(VU_ZERO_END_A_SIGNAL, EXIT_INFO_REASON_SIGNALED, 11, w, sizeof w);
    CHECK(strcmp(w, "Android: signal 11 (REASON_SIGNALED)") == 0);
    vu_zero_mark_end_words(VU_ZERO_END_NONE, -1, 0, w, sizeof w);
    CHECK(strcmp(w, "no end written and no record from Android") == 0);
    for (int k = 0; k < VU_ZERO_ENDS; k++) {
        vu_zero_mark_end_words(k, EXIT_INFO_REASON_OTHER, 0, w, sizeof w);
        CHECK(w[0] != '\0');
    }
}

/* the stage table (vu_zero_mark.h), as the brief states it */
static void table(void)
{
    static const char *const kStage[VU_ZERO_STAGES] = {"none",   "trying",  "counting", "on",
                                                       "failed", "blocked", "unread"};
    static const char *const kEnd[VU_ZERO_ENDS] = {
        "clean",          "crash",          "loss",           "hang",         "watchdog",
        "Android-crash",  "Android-ANR",    "Android-signal", "Android-kill", "Android-user",
        "Android-system", "Android-update", "Android-self",   "no-evidence"};
    /* the ends the evidence calls bad */
    static const int kBad[VU_ZERO_ENDS] = {0, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0};
    printf("stage table (1: the cull blocked for the version):\n");
    for (int st = 0; st < VU_ZERO_STAGES; st++) {
        printf("  %-8s", kStage[st]);
        for (int e = 0; e < VU_ZERO_ENDS; e++) {
            int want;
            switch (st) {
            case VU_ZERO_STAGE_NONE:
                want = 0;
                break;
            case VU_ZERO_STAGE_TRYING:
            case VU_ZERO_STAGE_UNREAD:
                want = e != VU_ZERO_END_CLEAN;
                break;
            case VU_ZERO_STAGE_COUNTING:
            case VU_ZERO_STAGE_ON:
                want = kBad[e];
                break;
            default:
                want = 1;
                break;
            }
            const int got = vu_zero_mark_blocks(st, e);
            printf(" %s=%d", kEnd[e], got);
            CHECK(got == want);
        }
        printf("\n");
    }
}

static void decide(void)
{
    fails += mrc_decide(vu_zero_mark_decide, "the previous run: zero-area cull: ");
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

/* the previous run's last-run-previous.txt ending in end (NULL: none) */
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
    fails += mrc_step(dir, "vu-zero-mark.txt", "ICO_VU_ZERO", vu_zero_mark_step, prevRun);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("usage: vu_zero_mark_test <folder>\n");
        return 2;
    }
    ends();
    table();
    decide();
    step(argv[1]);
    if (fails != 0) {
        printf("vu_zero_mark_test: %d failures\n", fails);
        return 1;
    }
    printf("vu_zero_mark_test: ok\n");
    return 0;
}
