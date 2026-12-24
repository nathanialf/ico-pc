/* rd_check_record_test.c: the start-up self-tests' record (rd_check_record.h),
 * its pure part: the key's parts (the device, the build, the unit's inputs,
 * "?" for one not given), the record's verdict (no file, a hit passed and
 * failed with their date and detail, a miss on another unit, a key changed
 * in each of its parts, a line this program does not read), a verdict put
 * (first, its own key's line replaced, the other units' kept, a unit's keys
 * past RD_CKR_PER_UNIT dropped, the round trip), and why the record is not
 * taken (the tests' word, a bad end before, the loss ladder, none).  Then the
 * same for every recorded unit of rd_ckr_units through rd_ckr_choose, the
 * start's own decision (a fake record file: a miss, a hit, a key changed, a
 * bad end before rerunning a recorded verdict, a tests' word, a recorded
 * failure kept), and every unit's lines at two keys of the phone's length
 * kept together in one file the size the renderer reads; and the start's own
 * lines held through a run of many sizes (rd_ckr_put_held).
 * Exit 0 on success, 1 on a failure. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_check_record.h"
#include "../../test/ico_check.h"

/* the lines a start used: SCENE at 1x (rd_ckr_put_held) */
static bool startAt1x(const char *line, size_t len)
{
    const char *p = strstr(line, "SCENE 512x448");
    return p != NULL && p < line + len;
}

/* a run through many sizes: the start's line stays, the others make room */
static void heldLines(void)
{
    static char rec[RD_CKR_TEXT], rec2[RD_CKR_TEXT];
    char key[700], date[48], detail[64], in[64];
    rd_ckr_key(key, sizeof key, "dev", "v", "SCENE 512x448");
    rd_ckr_put(NULL, "tail depth", true, "d", "at 1x", key, rec, sizeof rec);
    rd_ckr_put(rec, "vu lean", true, "d", "lean", key, rec2, sizeof rec2);
    memcpy(rec, rec2, sizeof rec);
    for (int i = 0; i < 3 * RD_CKR_PER_UNIT; i++) {
        char k[700];
        snprintf(in, sizeof in, "SCENE %dx720", 1000 + i);
        rd_ckr_key(k, sizeof k, "dev", "v", in);
        rd_ckr_put_held(rec, "tail depth", true, "d", "-", k, rec2, sizeof rec2, startAt1x);
        memcpy(rec, rec2, sizeof rec);
        CHECK(rd_ckr_decide(rec, "tail depth", k, date, sizeof date, detail, sizeof detail) ==
                  RD_CKR_PASSED,
              "size %d not kept", i);
    }
    CHECK(rd_ckr_decide(rec, "tail depth", key, date, sizeof date, detail, sizeof detail) ==
              RD_CKR_PASSED,
          "the start's line pushed out");
    CHECK(rd_ckr_decide(rec, "vu lean", key, date, sizeof date, detail, sizeof detail) ==
          RD_CKR_PASSED);
    int lines = 0;
    for (const char *p = rec; (p = strchr(p, '\n')) != NULL; p++) {
        lines++;
    }
    CHECK(lines == RD_CKR_PER_UNIT + 1, "%d lines", lines);

    /* every unit at as many keys as it may keep: none pushes out another's */
    rec[0] = '\0';
    for (int k = 0; k < RD_CKR_PER_UNIT; k++) {
        for (int u = 0; u < RD_CKR_UNITS; u++) {
            snprintf(in, sizeof in, "SCENE %dx720", 1000 + k);
            rd_ckr_key(key, sizeof key, "dev", "v", in);
            rd_ckr_put(rec, rd_ckr_units[u].name, true, "d", "-", key, rec2, sizeof rec2);
            memcpy(rec, rec2, sizeof rec);
        }
    }
    rd_ckr_key(key, sizeof key, "dev", "v", "SCENE 1000x720");
    for (int u = 0; u < RD_CKR_UNITS; u++) {
        CHECK(rd_ckr_decide(rec, rd_ckr_units[u].name, key, date, sizeof date, detail,
                            sizeof detail) == RD_CKR_PASSED,
              "%s's oldest line pushed out by another unit's", rd_ckr_units[u].name);
    }
}

int main(void)
{
    heldLines();
    char key[700], k2[700], date[48], detail[64], out[4096], out2[4096], why[200];

    /* the key: the device, the build, the inputs */
    rd_ckr_key(key, sizeof key, "Adreno (TM) 640 (Qualcomm 512.530, Vulkan)",
               "v0.12.5 (commit 0123abc)", "SCENE 3042x1440, dual-source blend");
    CHECK_STR(key, "Adreno (TM) 640 (Qualcomm 512.530, Vulkan) | v0.12.5 (commit 0123abc) | "
                   "SCENE 3042x1440, dual-source blend");
    rd_ckr_key(k2, sizeof k2, NULL, "", NULL);
    CHECK_STR(k2, "? | ? | ?");

    /* no file, an empty one: run */
    CHECK(rd_ckr_decide(NULL, "tail depth", key, date, sizeof date, detail, sizeof detail) ==
          RD_CKR_RUN);
    CHECK(rd_ckr_decide("", "tail depth", key, date, sizeof date, detail, sizeof detail) ==
          RD_CKR_RUN);

    /* put, then a hit */
    size_t n = rd_ckr_put(NULL, "tail depth", true, "2026-12-12 10:15",
                          "form2 refused 0, list 11 1", key, out, sizeof out);
    CHECK(n == strlen(out) && n > 0);
    CHECK(rd_ckr_decide(out, "tail depth", key, date, sizeof date, detail, sizeof detail) ==
          RD_CKR_PASSED);
    CHECK_STR(date, "2026-12-12 10:15");
    CHECK_STR(detail, "form2 refused 0, list 11 1");
    /* another unit: a miss */
    CHECK(rd_ckr_decide(out, "vu early", key, date, sizeof date, detail, sizeof detail) ==
          RD_CKR_RUN);
    CHECK(date[0] == '\0' && detail[0] == '\0');
    /* the key changed in each part: a miss */
    const char *dev[3] = {"Adreno (TM) 640 (Qualcomm 512.615, Vulkan)",
                          "Adreno (TM) 640 (Qualcomm 512.530, Vulkan)",
                          "Adreno (TM) 640 (Qualcomm 512.530, Vulkan)"};
    const char *ver[3] = {"v0.12.5 (commit 0123abc)", "v0.12.6 (commit 4567def)",
                          "v0.12.5 (commit 0123abc)"};
    const char *in[3] = {"SCENE 3042x1440, dual-source blend", "SCENE 3042x1440, dual-source blend",
                         "SCENE 1612x720, dual-source blend"};
    for (int i = 0; i < 3; i++) {
        rd_ckr_key(k2, sizeof k2, dev[i], ver[i], in[i]);
        CHECK(rd_ckr_decide(out, "tail depth", k2, date, sizeof date, detail, sizeof detail) ==
                  RD_CKR_RUN,
              "part %d", i);
    }

    /* a recorded failure: kept, its own line replaced (one line for the key) */
    n = rd_ckr_put(out, "tail depth", false, "2026-12-12 11:00", NULL, key, out2, sizeof out2);
    CHECK(rd_ckr_decide(out2, "tail depth", key, date, sizeof date, detail, sizeof detail) ==
          RD_CKR_FAILED);
    CHECK_STR(date, "2026-12-12 11:00");
    CHECK_STR(detail, "-");
    CHECK(strstr(out2, "passed") == NULL, "%s", out2);
    CHECK(strchr(out2, '\n') == out2 + n - 1, "one line: %s", out2);

    /* other units kept; a unit's keys past RD_CKR_PER_UNIT dropped, the newest first */
    n = rd_ckr_put(out2, "vu early", true, "d", "twins ffffff", key, out, sizeof out);
    char kk[RD_CKR_PER_UNIT + 2][400];
    for (int i = 0; i < RD_CKR_PER_UNIT + 2; i++) {
        char inp[64];
        snprintf(inp, sizeof inp, "SCENE %dx720", 1000 + i);
        rd_ckr_key(kk[i], sizeof kk[i], dev[0], ver[0], inp);
        rd_ckr_put(out, "shadow rects", true, "d", NULL, kk[i], out2, sizeof out2);
        memcpy(out, out2, sizeof out);
    }
    CHECK(rd_ckr_decide(out, "vu early", key, date, sizeof date, detail, sizeof detail) ==
          RD_CKR_PASSED);
    CHECK_STR(detail, "twins ffffff");
    CHECK(rd_ckr_decide(out, "tail depth", key, date, sizeof date, detail, sizeof detail) ==
          RD_CKR_FAILED);
    for (int i = 0; i < RD_CKR_PER_UNIT + 2; i++) {
        const int want = i >= 2 ? RD_CKR_PASSED : RD_CKR_RUN;
        CHECK(rd_ckr_decide(out, "shadow rects", kk[i], date, sizeof date, detail, sizeof detail) ==
                  want,
              "key %d", i);
    }
    CHECK(strncmp(out, "shadow rects\tpassed\td\t-\t", 24) == 0, "newest first: %s", out);

    /* a line this program does not read: run, and dropped at the next put */
    const char *odd = "tail depth\tmaybe\td\t-\tk\nnot a record\n";
    rd_ckr_key(k2, sizeof k2, NULL, NULL, NULL);
    CHECK(rd_ckr_decide("tail depth\tmaybe\td\t-\t? | ? | ?\n", "tail depth", k2, date, sizeof date,
                        detail, sizeof detail) == RD_CKR_RUN);
    rd_ckr_put(odd, "vu early", true, "d", "twins 1", k2, out, sizeof out);
    CHECK(strstr(out, "maybe") == NULL && strstr(out, "not a record") == NULL, "%s", out);

    /* why the record is not taken */
    CHECK(rd_ckr_rerun(NULL, NULL, 0, why, sizeof why) == NULL && why[0] == '\0');
    CHECK(rd_ckr_rerun(NULL, "", 0, why, sizeof why) == NULL);
    CHECK(rd_ckr_rerun("ICO_RD_TAIL_DEPTH=sabotage", "x", 2, why, sizeof why) != NULL);
    CHECK_STR(why, "the tests' word ICO_RD_TAIL_DEPTH=sabotage asks for the test");
    CHECK(rd_ckr_rerun(NULL, "the run before ended badly (a crash: SIGSEGV)", 0, why, sizeof why) !=
          NULL);
    CHECK_STR(why, "the run before ended badly (a crash: SIGSEGV)");
    CHECK(rd_ckr_rerun(NULL, NULL, 1, why, sizeof why) != NULL);
    CHECK_STR(why, "the loss ladder: ICO_LOSS_ROW 1");
    /* every recorded unit: a fake record through the start's decision */
    CHECK(RD_CKR_UNITS == 18);
    static char rec[RD_CKR_TEXT], rec2[RD_CKR_TEXT];
    const char *dev0 =
        "Adreno (TM) 640 (Qualcomm Technologies Inc. Adreno Vulkan Driver 512.490.0, "
        "Vulkan)";
    const char *dev1 =
        "Adreno (TM) 640 (Qualcomm Technologies Inc. Adreno Vulkan Driver 512.530.0, "
        "Vulkan)";
    for (int u = 0; u < RD_CKR_UNITS; u++) {
        const RdCkrUnit *un = &rd_ckr_units[u];
        const char *name = un->name;
        int was = -2;
        CHECK(un->words[0] != NULL && strncmp(un->words[0], "ICO_RD_", 7) == 0, "%s", name);
        CHECK(rd_ckr_unit_words(name) == un->words, "%s", name);
        rd_ckr_key(key, sizeof key, dev0, "v0.12.5 (commit 0123abc)",
                   "SCENE 3042x1440 GS 816x448, DISPLAY 3040x1440, dual-source blend, checks "
                   "before 0123456789abcdef");
        /* a miss: no line, the test runs, nothing recorded */
        CHECK(rd_ckr_choose("", name, key, NULL, NULL, 0, &was, date, sizeof date, detail,
                            sizeof detail, why, sizeof why) == RD_CKR_RUN &&
                  was == RD_CKR_RUN,
              "%s miss", name);
        /* the test passed and was written: a hit */
        rd_ckr_put(NULL, name, true, "2026-12-13 09:00", "d 1", key, rec, sizeof rec);
        CHECK(rd_ckr_choose(rec, name, key, NULL, NULL, 0, &was, date, sizeof date, detail,
                            sizeof detail, why, sizeof why) == RD_CKR_PASSED,
              "%s hit", name);
        CHECK_STR(detail, "d 1");
        /* the key changed (the driver updated): the test runs */
        rd_ckr_key(k2, sizeof k2, dev1, "v0.12.5 (commit 0123abc)",
                   "SCENE 3042x1440 GS 816x448, DISPLAY 3040x1440, dual-source blend, checks "
                   "before 0123456789abcdef");
        CHECK(rd_ckr_choose(rec, name, k2, NULL, NULL, 0, &was, date, sizeof date, detail,
                            sizeof detail, why, sizeof why) == RD_CKR_RUN &&
                  was == RD_CKR_RUN,
              "%s key change", name);
        /* the run before ended badly: the recorded verdict not taken, said */
        CHECK(rd_ckr_choose(rec, name, key, NULL, "the run before ended badly (a crash: SIGSEGV)",
                            0, &was, date, sizeof date, detail, sizeof detail, why,
                            sizeof why) == RD_CKR_RUN &&
                  was == RD_CKR_PASSED,
              "%s bad end", name);
        CHECK_STR(why, "the run before ended badly (a crash: SIGSEGV)");
        CHECK(rd_ckr_choose(rec, name, key, NULL, NULL, 1, &was, date, sizeof date, detail,
                            sizeof detail, why, sizeof why) == RD_CKR_RUN,
              "%s loss", name);
        /* a tests' word of the unit: the test runs */
        char w[96];
        snprintf(w, sizeof w, "%s=sabotage", un->words[0]);
        CHECK(rd_ckr_choose(rec, name, key, w, NULL, 0, &was, date, sizeof date, detail,
                            sizeof detail, why, sizeof why) == RD_CKR_RUN &&
                  was == RD_CKR_PASSED,
              "%s word", name);
        /* a recorded failure: kept, the unit off without its test */
        rd_ckr_put(rec, name, false, "2026-12-13 09:05", "-", key, rec2, sizeof rec2);
        CHECK(rd_ckr_choose(rec2, name, key, NULL, NULL, 0, &was, date, sizeof date, detail,
                            sizeof detail, why, sizeof why) == RD_CKR_FAILED,
              "%s recorded failure", name);
        CHECK_STR(date, "2026-12-13 09:05");
    }

    /* every unit at two keys of the phone's length: all kept in one file the renderer reads */
    rec[0] = '\0';
    for (int k = 0; k < 2; k++) {
        for (int u = 0; u < RD_CKR_UNITS; u++) {
            char in[400];
            snprintf(in, sizeof in,
                     "SCENE %dx1440 GS 816x448, DISPLAY 3040x1440, dual-source blend, VU "
                     "pre-pass on (stores), zero-area cull on, discard-free twins off, fast pixel "
                     "build off, one-pass blend on, destination read 0, depth first off, native "
                     "draw drawing, checks before 0123456789abcdef",
                     3040 + 2 * k);
            rd_ckr_key(key, sizeof key, dev0, "v0.12.5 (commit 0123abc)", in);
            const size_t m = rd_ckr_put(rec, rd_ckr_units[u].name, true, "2026-12-13 09:00",
                                        "entries fffff two-pass 0 arm 0", key, rec2, sizeof rec2);
            CHECK(m > 0 && m < RD_CKR_TEXT - 1u);
            memcpy(rec, rec2, m + 1u);
        }
    }
    for (int k = 0; k < 2; k++) {
        for (int u = 0; u < RD_CKR_UNITS; u++) {
            char in[400];
            snprintf(in, sizeof in,
                     "SCENE %dx1440 GS 816x448, DISPLAY 3040x1440, dual-source blend, VU "
                     "pre-pass on (stores), zero-area cull on, discard-free twins off, fast pixel "
                     "build off, one-pass blend on, destination read 0, depth first off, native "
                     "draw drawing, checks before 0123456789abcdef",
                     3040 + 2 * k);
            rd_ckr_key(key, sizeof key, dev0, "v0.12.5 (commit 0123abc)", in);
            CHECK(rd_ckr_decide(rec, rd_ckr_units[u].name, key, date, sizeof date, detail,
                                sizeof detail) == RD_CKR_PASSED,
                  "%s at key %d kept", rd_ckr_units[u].name, k);
        }
    }
    return ico_check_summary("rd_check_record");
}
