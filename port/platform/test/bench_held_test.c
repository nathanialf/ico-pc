/*
 * port/platform/test/bench_held_test.c
 *
 * An rc build's held frames (bench_held.h), over made-up records, moments
 * and frames:
 *   - held-at's moments read ("42:4428,40:11714"), added up to 16 in all,
 *     refused: no list, not STAGE:TICK, a zero tick, a stage over 999, a ','
 *     at the end, more than 16 in one list or in all;
 *   - the worst mode: nothing armed in a stage's first 30 pictures; the
 *     first score after them armed; one picture's spike among slower ones
 *     not armed (the median of three); a pause or a movie (a record that does
 *     not count) ends the run of three; the records up to four frames after a
 *     copy not counted; a stage's worst replaced only by a score above the
 *     margin (0.5 ms or 2 %) and 30 pictures after its last copy; a higher
 *     score moves an arm the pump has not taken; a stage's change drops its
 *     arm and starts its settle again; the held frame's own GPU time filled
 *     from its own record; nothing armed with the mode off;
 *   - the moments: due at their tick and up to 90 ticks later, missed past
 *     that (said why), another stage's left pending;
 *   - the slots: a stage's worst takes its own slot again and gives its bytes
 *     back, at most 10 stages' worst, at most 16 frames, the 160 MB bound, a
 *     frame over 64 MB refused;
 *   - held-save's bookkeeping: a saved slot's bytes freed, its name
 *     (worst-<stage>-<tick>.rddump, at-<stage>-<tick>.rddump), its index line
 *     under the header, and the status's lists.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bench_held.h"

static int fails;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

static char why[256];

static void refused_list(const char *list, const char *words)
{
    IcoHeldAt at[ICO_HELD_AT_MAX];
    const int r = ico_held_at_read(list, at, ICO_HELD_AT_MAX, why, sizeof(why));
    CHECK(r == -1, "\"%s\" refused (%d)", list, r);
    CHECK(strstr(why, words) != NULL, "\"%s\": why \"%s\" holds \"%s\"", list, why, words);
}

static void moments_read(void)
{
    IcoHeldAt at[ICO_HELD_AT_MAX];
    IcoHeld h;
    char list[256];

    CHECK(ico_held_at_read("42:4428,40:11714", at, ICO_HELD_AT_MAX, why, sizeof(why)) == 2 &&
              at[0].stage == 42 && at[0].tick == 4428u && at[1].stage == 40 &&
              at[1].tick == 11714u && at[0].state == ICO_HELD_AT_PENDING && at[1].slot == -1,
          "two moments read");
    CHECK(ico_held_at_read("0:1", at, ICO_HELD_AT_MAX, why, sizeof(why)) == 1 && at[0].stage == 0,
          "stage 0, tick 1");
    refused_list("", "no moment");
    refused_list("42", "a moment is STAGE:TICK");
    refused_list("42:", "a moment is STAGE:TICK");
    refused_list(":5", "a moment is STAGE:TICK");
    refused_list("42:0", "a moment is STAGE:TICK");
    refused_list("1000:5", "a moment is STAGE:TICK");
    refused_list("42:12a", "a moment is STAGE:TICK");
    refused_list("42:4428,", "a ',' with no moment");
    refused_list("42:4428,,40:1", "a moment is STAGE:TICK");
    ico_held_init(&h);
    list[0] = '\0';
    for (int i = 1; i <= 10; i++) {
        snprintf(list + strlen(list), sizeof(list) - strlen(list), "%s1:%d", i > 1 ? "," : "", i);
    }
    CHECK(ico_held_at_add(&h, list, why, sizeof(why)) == 10 && h.nAt == 10, "ten added");
    CHECK(ico_held_at_add(&h, "2:1,2:2,2:3,2:4,2:5,2:6,2:7", why, sizeof(why)) == -1 &&
              h.nAt == 10 && strstr(why, "in all") != NULL,
          "seven more refused whole: 16 in all (%s)", why);
    CHECK(ico_held_at_add(&h, "2:1,2:2,2:3,2:4,2:5,2:6", why, sizeof(why)) == 6 && h.nAt == 16,
          "six more: 16");
    CHECK(ico_held_at_add(&h, "3:1", why, sizeof(why)) == -1 && strstr(why, "already") != NULL,
          "a seventeenth refused (%s)", why);
}

/* n records of stage, frames from *frame on, each gpu ms; the arms seen */
static int feed(IcoHeld *h, int stage, uint32_t *frame, int n, double gpu, int counts)
{
    int arms = 0;
    for (int i = 0; i < n; i++) {
        arms += ico_held_see(h, stage, counts, (*frame)++, gpu);
    }
    return arms;
}

/* every slot's held bytes freed (the store has no call that lets them all
   go: play writes or replaces each; a test that begins the store again or
   ends gives its copies back, which LeakSanitizer otherwise reports: asan's
   CI shard, 2026-12-03, 224 bytes in 17 copies of take() and slots()) */
static void release(IcoHeld *h)
{
    for (int i = 0; i < ICO_HELD_SLOTS; i++) {
        if (h->slot[i].bytes != NULL) {
            ico_held_saved(h, i);
        }
    }
}

/* the pump's copy: the arm into its stage's slot (bytes malloc'd) */
static int take(IcoHeld *h, uint32_t frameCopied, uint32_t newest, size_t len)
{
    const int i = ico_held_slot_for(h, ICO_HELD_WORST, h->armStage, len, why, sizeof(why));
    if (i < 0) {
        return -1;
    }
    ico_held_put(h, i, ICO_HELD_WORST, h->armStage, 11, frameCopied + 1u, frameCopied, malloc(16),
                 len, 30.0, newest, -1);
    return i;
}

static void worst(void)
{
    IcoHeld h;
    uint32_t f = 100;
    int i;

    ico_held_init(&h);
    CHECK(feed(&h, 40, &f, 40, 50.0, 1) == 0 && !h.armed, "the mode off: nothing armed");
    ico_held_init(&h);
    h.worstOn = 1;
    f = 100;
    CHECK(feed(&h, 40, &f, ICO_HELD_SETTLE, 50.0, 1) == 0, "the stage's first 30 not counted");
    CHECK(ico_held_see(&h, 40, 1, f++, 50.0) == 1 && h.armed && h.armStage == 40 &&
              h.armRecFrame == 130u && h.armScore == 50.0 && h.armPicture == 50.0,
          "the first score after them armed (frame %u, %.1f)", h.armRecFrame, h.armScore);
    CHECK(ico_held_see(&h, 40, 1, f++, 49.0) == 0 && h.armRecFrame == 130u,
          "a lower score leaves the arm");
    CHECK(ico_held_see(&h, 40, 1, f++, 60.0) == 0, "median of 50, 49, 60 = 50: not higher");
    CHECK(ico_held_see(&h, 40, 1, f++, 61.0) == 1 && h.armScore == 60.0 && h.armRecFrame == 133u,
          "a higher score moves the arm (%.1f)", h.armScore);
    /* the pump copies the newest frame, two after the record */
    i = take(&h, 135, 135, 10u << 20);
    CHECK(i >= 0 && h.slot[i].use == ICO_HELD_WORST && h.slot[i].stage == 40 &&
              h.slot[i].frame == 135u && h.slot[i].recFrame == 133u && h.slot[i].scoreMs == 60.0 &&
              h.slot[i].pictureMs == 61.0 && h.slot[i].copies == 1u && !h.armed &&
              h.guardFrame == 135u + ICO_HELD_GUARD && h.bytes == (10u << 20),
          "the copy: its record, score, guard and bytes");
    /* the records of the frames the copy may have delayed: not counted, but
       the held frame's own record gives its own time */
    f = 134;
    CHECK(feed(&h, 40, &f, 1, 70.0, 1) == 0 && ico_held_see(&h, 40, 1, f++, 58.5) == 0 &&
              h.slot[i].ownMs == 58.5,
          "the held frame's own GPU time (%.2f)", h.slot[i].ownMs);
    CHECK(feed(&h, 40, &f, 4, 90.0, 1) == 0, "frames up to the guard not counted");
    CHECK(f == 140u && h.nLast == 0, "the run ends in the guard (%u, %d)", f, h.nLast);
    /* a higher score inside the gap: not armed until 30 pictures after the copy */
    CHECK(feed(&h, 40, &f, ICO_HELD_GAP - 1, 70.0, 1) == 0, "inside the gap: not armed");
    CHECK(ico_held_see(&h, 40, 1, f++, 70.0) == 1 && h.armScore == 70.0, "after the gap: armed");
    i = take(&h, f - 1, f - 1, 12u << 20);
    CHECK(i >= 0 && h.slot[i].copies == 2u && h.slot[i].scoreMs == 70.0 && h.bytes == (12u << 20) &&
              h.slot[i].ownMs < 0.0,
          "replaced in its own slot, its bytes given back (%zu)", h.bytes);
    f += ICO_HELD_GUARD + 1;
    /* the margin: 2 % of 70 is 1.4 ms */
    CHECK(feed(&h, 40, &f, 40, 71.3, 1) == 0, "71.3 is inside the margin of 70");
    CHECK(ico_held_see(&h, 40, 1, f++, 71.5) == 0, "the median still 71.3");
    CHECK(ico_held_see(&h, 40, 1, f++, 71.5) == 1, "71.5 is above it");
    ico_held_disarm(&h, 1);
    CHECK(!h.armed && h.gone == 1u, "an arm whose frame was gone dropped");
    /* one picture's spike among slower ones: the median holds it (a record
       that does not count first: the run of three begins again) */
    (void)ico_held_see(&h, 40, 0, f++, -1.0);
    CHECK(feed(&h, 40, &f, 3, 60.0, 1) == 0 && ico_held_see(&h, 40, 1, f++, 200.0) == 0 &&
              ico_held_see(&h, 40, 1, f++, 60.0) == 0,
          "one picture's spike not armed");
    /* a record that does not count (the pause, a movie) ends the run */
    (void)ico_held_see(&h, 40, 0, f++, -1.0);
    CHECK(feed(&h, 40, &f, 2, 90.0, 1) == 0 && ico_held_see(&h, 40, 0, f++, 90.0) == 0 &&
              ico_held_see(&h, 40, 1, f++, 90.0) == 0 && h.nLast == 1,
          "a pause ends the run of three");
    CHECK(feed(&h, 40, &f, 2, 90.0, 1) == 1, "then three in a row arm it");
    /* another stage: the arm dropped, its settle begun */
    CHECK(ico_held_see(&h, 42, 1, f++, 80.0) == 0 && !h.armed && h.stagePics == 1u,
          "a stage's change drops the arm");
    CHECK(feed(&h, 42, &f, ICO_HELD_SETTLE - 1, 80.0, 1) == 0 &&
              ico_held_see(&h, 42, 1, f++, 80.0) == 1 && h.armStage == 42,
          "the new stage armed after its own settle");
    release(&h);
}

static void slots(void)
{
    IcoHeld h;
    int i;

    ico_held_init(&h);
    CHECK(ico_held_slot_for(&h, ICO_HELD_WORST, 1, 0, why, sizeof(why)) == -1 &&
              ico_held_slot_for(&h, ICO_HELD_WORST, 1, (64u << 20) + 1u, why, sizeof(why)) == -1 &&
              strstr(why, "a frame") != NULL,
          "an empty frame and one over 64 MB refused (%s)", why);
    for (int s = 0; s < ICO_HELD_WORST_STAGES; s++) {
        h.armStage = s;
        CHECK(take(&h, (uint32_t)s, (uint32_t)s, 1u << 20) == s, "stage %d's worst in slot %d", s,
              s);
    }
    CHECK(ico_held_slot_for(&h, ICO_HELD_WORST, 99, 1u << 20, why, sizeof(why)) == -1 &&
              strstr(why, "stages") != NULL,
          "an eleventh stage refused (%s)", why);
    CHECK(ico_held_slot_for(&h, ICO_HELD_WORST, 3, 1u << 20, why, sizeof(why)) == 3,
          "a held stage's own slot");
    for (int a = 0; a < ICO_HELD_SLOTS - ICO_HELD_WORST_STAGES; a++) {
        i = ico_held_slot_for(&h, ICO_HELD_AT, 5, 1u << 20, why, sizeof(why));
        CHECK(i == ICO_HELD_WORST_STAGES + a, "a moment in slot %d (%d)", ICO_HELD_WORST_STAGES + a,
              i);
        ico_held_put(&h, i, ICO_HELD_AT, 5, 1, 7, 7, malloc(8), 1u << 20, 1.0, 7, -1);
    }
    CHECK(ico_held_slot_for(&h, ICO_HELD_AT, 5, 1, why, sizeof(why)) == -1 &&
              strstr(why, "all 16 slots") != NULL,
          "all slots in use (%s)", why);
    /* the byte bound */
    release(&h);
    ico_held_init(&h);
    h.armStage = 1;
    CHECK(take(&h, 1, 1, 60u << 20) >= 0, "60 MB");
    h.armStage = 2;
    CHECK(take(&h, 2, 2, 60u << 20) >= 0, "120 MB");
    CHECK(ico_held_slot_for(&h, ICO_HELD_WORST, 3, 41u << 20, why, sizeof(why)) == -1 &&
              strstr(why, "160 MB") != NULL,
          "161 MB refused (%s)", why);
    CHECK(ico_held_slot_for(&h, ICO_HELD_WORST, 2, 64u << 20, why, sizeof(why)) == 1,
          "a stage's replacement counts its own bytes as given back");
    ico_held_saved(&h, 0);
    CHECK(h.slot[0].bytes == NULL && h.slot[0].saved && h.bytes == (60u << 20) &&
              ico_held_count(&h) == 1,
          "a saved frame's bytes freed (%zu)", h.bytes);
    CHECK(ico_held_slot_for(&h, ICO_HELD_WORST, 3, 64u << 20, why, sizeof(why)) == 2,
          "then 64 MB more fits");
    ico_held_saved(&h, 1);
    release(&h);
}

static void moments_due(void)
{
    IcoHeld h;
    char words[400];
    int i;

    ico_held_init(&h);
    CHECK(ico_held_at_add(&h, "42:4428,40:11714,45:9923", why, sizeof(why)) == 3, "three");
    CHECK(ico_held_at_due(&h, 42, 4427) == -1, "before its tick");
    CHECK(ico_held_at_due(&h, 41, 4500) == -1 && h.at[0].state == ICO_HELD_AT_PENDING,
          "another stage left pending");
    CHECK(ico_held_at_due(&h, 42, 4428 + ICO_HELD_AT_LATE) == 0, "due up to 90 ticks after");
    i = ico_held_slot_for(&h, ICO_HELD_AT, 42, 5u << 20, why, sizeof(why));
    ico_held_put(&h, i, ICO_HELD_AT, 42, 5, 4429, 4428, malloc(8), 5u << 20, 22.5, 4428, 0);
    CHECK(h.at[0].state == ICO_HELD_AT_KEPT && h.at[0].slot == i && h.slot[i].at == 0,
          "kept in its slot");
    CHECK(ico_held_at_due(&h, 42, 4430) == -1, "not due again");
    CHECK(ico_held_at_due(&h, 45, 9923 + ICO_HELD_AT_LATE + 1) == -1 &&
              h.at[2].state == ICO_HELD_AT_MISSED && strstr(h.at[2].why, "Main tick 10014") != NULL,
          "past its late bound: missed (%s)", h.at[2].why);
    ico_held_at_refuse(&h, 1, "the renderer held no frame to copy");
    ico_held_at_words(&h, words, sizeof(words));
    CHECK(strcmp(words, "42@4428#4428:held,40@11714:refused,45@9923:missed") == 0,
          "the moments' words (%s)", words);
    ico_held_saved(&h, i);
    ico_held_at_words(&h, words, sizeof(words));
    CHECK(strcmp(words, "42@4428#4428:saved,40@11714:refused,45@9923:missed") == 0, "saved (%s)",
          words);
    CHECK(ico_held_name(&h, i, words, sizeof(words)) > 0 && strcmp(words, "at-42-4428.rddump") == 0,
          "a moment's name: its own tick (%s)", words);
}

static void index_and_words(void)
{
    IcoHeld h;
    char line[256], words[400];
    uint32_t f = 1;

    ico_held_init(&h);
    h.worstOn = 1;
    (void)feed(&h, 40, &f, ICO_HELD_SETTLE + 3, 57.4, 1);
    CHECK(h.armed, "armed");
    const int i = take(&h, f, f, 1234567);
    CHECK(i >= 0, "taken");
    ico_held_worst_words(&h, words, sizeof(words));
    CHECK(strcmp(words, "40@35#34:57.40/-") == 0, "the worst's words before its own time (%s)",
          words);
    (void)ico_held_see(&h, 40, 1, 34, 58.1);
    ico_held_saved(&h, i);
    ico_held_worst_words(&h, words, sizeof(words));
    CHECK(strcmp(words, "40@35#34:57.40/58.10:saved") == 0, "its own time, saved (%s)", words);
    CHECK(ico_held_name(&h, i, line, sizeof(line)) > 0 && strcmp(line, "worst-40-35.rddump") == 0,
          "the worst's name: its copy's tick (%s)", line);
    CHECK(ico_held_index_header(line, sizeof(line)) > 0 &&
              strcmp(line, "name\tsource\tkind\tstage\ttick\tframe\tgpu_ms\tpicture_ms\town_ms\t"
                           "record_frame\tbytes\tcopy_ms\tat_tick\n") == 0,
          "the index's header");
    CHECK(ico_held_index_line(&h, i, "deja", line, sizeof(line)) > 0 &&
              strcmp(line, "worst-40-35.rddump\tworst\tdeja\t40\t35\t34\t57.40\t57.40\t58.10\t31\t"
                           "1234567\t30.0\t-\n") == 0,
          "the worst's index line (%s)", line);
}

int main(void)
{
    moments_read();
    worst();
    slots();
    moments_due();
    index_and_words();
    printf("bench_held_test: %s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
