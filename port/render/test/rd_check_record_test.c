/* rd_check_record_test.c: the start-up self-tests' record (rd_check_record.h),
 * its pure part: the key's parts (the device, the build, the unit's inputs,
 * "?" for one not given), the record's verdict (no file, a hit passed and
 * failed with their date and detail, a miss on another unit, a key changed
 * in each of its parts, a line this program does not read), a verdict put
 * (first, its own key's line replaced, the other units' kept, a unit's keys
 * past RD_CKR_PER_UNIT dropped, the round trip), and why the record is not
 * taken (the tests' word, a bad end before, the loss ladder, none).
 * Exit 0 on success, 1 on a failure. */
#include <stdio.h>
#include <string.h>

#include "rd_check_record.h"
#include "../../test/ico_check.h"

int main(void)
{
    char key[400], k2[400], date[48], detail[64], out[4096], out2[4096], why[200];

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
    return ico_check_summary("rd_check_record");
}
