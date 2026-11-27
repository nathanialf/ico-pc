/*
 * port/platform/test/diag179_plan_test.c
 *
 * Issue 179's test build's pure parts (diag179_plan.h), each start of the
 * run modelled as a parse of the file the start before wrote: the table,
 * the file's round trip, a step that "loses the device" (the next start
 * marks it lost with what was in flight, never runs it again and goes on
 * after it), a step the app left for the background (run again, at most
 * twice), the reopen cap, the time bound and the sizing, another build's
 * file, the player's skip, the frames' picks and the journey's presses.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "attempt_ledger.h"
#include "diag179_plan.h"
#include "bench_plan.h" /* the kept frames' kinds */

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

#define BUILD "v0.11.17-rc9 (commit test)"
#define CAP (256u * 1024u)

static char s_file[CAP];

/* a start: the file the last one wrote read again, the resume done */
static int start(IcoD179Progress *p)
{
    const int rc = ico_d179_parse(p, s_file, BUILD);
    const int lost = ico_d179_resume(p);
    (void)ico_d179_write(p, s_file, sizeof(s_file));
    return rc < 0 ? -1 : lost;
}

static void save(const IcoD179Progress *p)
{
    (void)ico_d179_write(p, s_file, sizeof(s_file));
}

static void testTable(void)
{
    int n = 0;
    const IcoD179Step *s = ico_d179_steps(&n);
    CHECK(n > 10 && n <= ICO_D179_STEPS_MAX, "the table's length %d", n);
    CHECK(s[0].kind == ICO_D179_K_JOURNEY && s[0].group == ICO_D179_G1,
          "the run starts with G1's journey");
    for (int i = 0; i < n; i++) {
        CHECK(ico_d179_step_index(s[i].id) == i, "step %s's index", s[i].id);
        CHECK(s[i].words && s[i].words[0], "step %s has words", s[i].id);
        CHECK(strchr(s[i].id, ' ') == NULL && strchr(s[i].id, '|') == NULL,
              "step %s's id is one word", s[i].id);
        if (i > 0) {
            CHECK(s[i].group >= s[i - 1].group, "the groups in order at %s", s[i].id);
            /* a group's risky steps after its safe bench steps */
            if (s[i].group == s[i - 1].group && s[i - 1].risky &&
                s[i - 1].kind == ICO_D179_K_BENCH && s[i].kind == ICO_D179_K_BENCH) {
                CHECK(s[i].risky, "a safe step %s after a risky one", s[i].id);
            }
        }
        if (s[i].kind == ICO_D179_K_BENCH && s[i].sw == ICO_D179_SW_NONE) {
            CHECK(s[i].exact, "the baseline against itself %s is compared", s[i].id);
        }
    }
    CHECK(ico_d179_step_index("no such step") == -1, "an unknown id");
}

/* every attempt-ledger row covered: its step exists, or a reason; the
   table in the ledger's order (a new row without a cover does not build) */
static void testCover(void)
{
    for (int row = 0; row < ICO_ATT_COUNT; row++) {
        int at = -1;
        const char *why = NULL;
        const char *step = ico_d179_cover(row, &at, &why);
        CHECK(at == row, "row %d (%s): the cover's place holds row %d", row, ico_attempt_name(row),
              at);
        if (step != NULL) {
            const int i = ico_d179_step_index(step);
            CHECK(i >= 0, "row %d (%s): its step %s exists", row, ico_attempt_name(row), step);
            CHECK(why == NULL, "row %d: a step and a reason", row);
        } else {
            CHECK(why != NULL && why[0] != '\0', "row %d (%s): neither a step nor a reason", row,
                  ico_attempt_name(row));
        }
    }
    const char *why = "x";
    CHECK(ico_d179_cover(ICO_ATT_COUNT, NULL, &why) == NULL, "past the rows");
    /* the in-play judge's five subjects each have a step of their own */
    CHECK(ico_d179_cover(ICO_ATT_AB_ZERO, NULL, NULL) != NULL &&
              ico_d179_cover(ICO_ATT_AB_NODISCARD, NULL, NULL) != NULL &&
              ico_d179_cover(ICO_ATT_AB_FASTPS, NULL, NULL) != NULL &&
              ico_d179_cover(ICO_ATT_AB_ND_CAMERA, NULL, NULL) != NULL &&
              ico_d179_cover(ICO_ATT_AB_ONEPASS, NULL, NULL) != NULL,
          "the judge's subjects");
}

/* a group's start lost: what it tried is not run, the rest of G2 is */
static void testStartLost(void)
{
    IcoD179Progress *p = calloc(1, sizeof(*p));
    s_file[0] = '\0';
    (void)start(p);
    int n = 0;
    (void)ico_d179_steps(&n);
    for (int i = 0; i < n; i++) {
        if (ico_d179_steps(NULL)[i].group < ICO_D179_G2) {
            p->state[i] = ICO_D179_DONE; /* every part before G2 in the run's order */
        }
    }
    const int st = ico_d179_group_start(ICO_D179_G2);
    CHECK(st >= 0 && ico_d179_steps(NULL)[st].kind == ICO_D179_K_START, "G2's start step");
    CHECK(ico_d179_group_now(p) == ICO_D179_G2, "G2 now");
    ico_d179_begin(p, st, "the start-up tests");
    save(p);
    CHECK(start(p) == 1 && p->state[st] == ICO_D179_LOST, "the start lost");
    const int closed = ico_d179_start_settle(p, ICO_D179_G2);
    CHECK(closed >= 5, "the attempts' steps closed (%d)", closed);
    const int zero = ico_d179_step_index("ab_zero");
    const int self2 = ico_d179_step_index("base_self2");
    CHECK(p->state[zero] == ICO_D179_NA && strstr(p->note[zero], "start lost") != NULL,
          "the cull's step not applicable (%s)", p->note[zero]);
    CHECK(p->state[self2] == ICO_D179_TODO, "the safe step of G2 still runs");
    CHECK(ico_d179_start_settle(p, ICO_D179_G1) == 0, "G1 has no start step");
    free(p);
}

/* the filters: which planned draws of a replay are compacted */
static void testCmpTake(void)
{
    IcoD179CmpFilter f = {ICO_D179_CMP_ONE, 0, UINT32_MAX};
    IcoD179CmpState st;
    memset(&st, 0, sizeof(st));
    /* one draw a replay, the first whose first value is a multiple of 4 */
    CHECK(!ico_d179_cmp_take(&f, &st, 5, 1, 0), "one: 5 is not a multiple of 4");
    CHECK(ico_d179_cmp_take(&f, &st, 8, 1, 0), "one: 8 is taken");
    CHECK(!ico_d179_cmp_take(&f, &st, 12, 1, 0), "one: only one a replay");
    memset(&st, 0, sizeof(st));
    f.kind = ICO_D179_CMP_UNALIGNED;
    f.lo = 1;
    f.hi = 3;
    /* the unaligned draws' ordinals 1 and 2 alone */
    const uint32_t vals[] = {4, 1, 2, 8, 3, 5, 6};
    int took[7];
    for (int i = 0; i < 7; i++) {
        took[i] = ico_d179_cmp_take(&f, &st, vals[i], 0, 0);
    }
    /* unaligned: 1 (ord 0), 2 (ord 1: taken), 3 (ord 2: taken), 5 (ord 3), 6 (ord 4) */
    CHECK(!took[0] && !took[1] && took[2] && !took[3] && took[4] && !took[5] && !took[6],
          "the unaligned range [1, 3): %d%d%d%d%d%d%d", took[0], took[1], took[2], took[3], took[4],
          took[5], took[6]);
    CHECK(st.ordinal == 5 && st.takes == 2, "ordinals %u takes %u", st.ordinal, st.takes);
    memset(&st, 0, sizeof(st));
    f.kind = ICO_D179_CMP_HIGH;
    f.lo = 0;
    f.hi = UINT32_MAX;
    CHECK(!ico_d179_cmp_take(&f, &st, 0, 1, 999u), "the place's class: no half known, all early");
    st.half = 1000u;
    CHECK(!ico_d179_cmp_take(&f, &st, 0, 1, 999u) && ico_d179_cmp_take(&f, &st, 0, 1, 1000u),
          "the place's class");
    f.kind = ICO_D179_CMP_LIST0;
    CHECK(ico_d179_cmp_take(&f, &st, 1, 1, 0) && !ico_d179_cmp_take(&f, &st, 1, 0, 0), "list 0");
    f.kind = ICO_D179_CMP_NONE;
    CHECK(!ico_d179_cmp_take(&f, &st, 0, 1, 0) && !ico_d179_cmp_take(&f, &st, 5, 0, 7),
          "none: no draw taken");
}

static void setAll(IcoD179Progress *p, int group, int state)
{
    int n = 0;
    (void)ico_d179_steps(&n);
    for (int i = 0; i < n; i++) {
        if (ico_d179_steps(NULL)[i].group == group) {
            p->state[i] = (uint8_t)state;
        }
    }
}

static int idx(const char *id)
{
    const int i = ico_d179_step_index(id);
    CHECK(i >= 0, "step %s", id);
    return i < 0 ? 0 : i;
}

/* the bisection, each start the file read again (a loss ends the start) */
static void testBisect(void)
{
    IcoD179Progress *p = calloc(1, sizeof(*p));
    char words[512];
    ico_d179_new(p, BUILD);
    for (int g = ICO_D179_G1; g < ICO_D179_G3; g++) {
        setAll(p, g, ICO_D179_DONE);
    }
    p->state[idx("g3_start")] = ICO_D179_DONE;
    p->state[idx("base_self4")] = ICO_D179_DONE;
    CHECK(ico_d179_cmp_answer(p, words, sizeof(words)) == 0 && strstr(words, "did not run"),
          "nothing run yet (%s)", words);
    CHECK(ico_d179_cmp_next(p) == idx("c_none"), "the lists made, none drawn, first");
    p->state[idx("c_none")] = ICO_D179_DONE;
    CHECK(ico_d179_cmp_next(p) == idx("c_one"), "the passing shape next");
    p->state[idx("c_one")] = ICO_D179_DONE;
    CHECK(ico_d179_cmp_next(p) == idx("c_aligned"), "then the aligned draws");
    p->state[idx("c_aligned")] = ICO_D179_DONE;
    CHECK(ico_d179_cmp_next(p) == idx("c_unaligned"), "then the unaligned");
    /* the unaligned lose it, 40 draws a replay at most */
    ico_d179_begin(p, idx("c_unaligned"), "x");
    p->takes[idx("c_unaligned")] = 40;
    save(p);
    (void)start(p);
    /* its first run lost (without the breadcrumbs): run again with them,
       its takes and its filter the first run's, the bisection's state kept */
    const int un = idx("c_unaligned");
    CHECK(p->state[un] == ICO_D179_TODO && p->armed[un] && p->takes[un] == 40,
          "lost: to run again with the breadcrumbs, its takes kept (%d %u)", p->state[un],
          p->takes[un]);
    CHECK(ico_d179_cmp_next(p) == un && !p->cmpSet[un], "the same sub-step again, its filter");
    ico_d179_begin(p, un, "x");
    ico_d179_cmp_keep_takes(p, un, 7u); /* the run with them cut short */
    CHECK(ico_d179_end(p, un, ICO_D179_LOST, "pass #9 began", 0.0, 0) == ICO_D179_LOST &&
              p->takes[un] == 40 && strstr(p->note[un], "pass #9") != NULL,
          "lost with its takes kept (%u: %s)", p->takes[un], p->note[un]);
    int k = ico_d179_cmp_next(p);
    CHECK(k == idx("c_half1") && p->cmp[k].kind == ICO_D179_CMP_UNALIGNED && p->cmp[k].lo == 0 &&
              p->cmp[k].hi == 20,
          "the first half of the unaligned [0, 20) (%d: %u-%u)", k, p->cmp[k].lo, p->cmp[k].hi);
    CHECK(p->state[idx("c_list0")] == ICO_D179_NA && p->state[idx("c_all")] == ICO_D179_NA,
          "the other splits not needed");
    p->state[k] = ICO_D179_DONE;
    save(p);
    (void)start(p); /* the planned halves come back from the file */
    k = ico_d179_cmp_next(p);
    CHECK(k == idx("c_half2") && p->cmp[k].lo == 20 && p->cmp[k].hi == 40,
          "the other half [20, 40) (%u-%u)", p->cmp[k].lo, p->cmp[k].hi);
    p->state[k] = ICO_D179_LOST;
    p->takes[k] = 20;
    k = ico_d179_cmp_next(p);
    CHECK(k == idx("c_half3") && p->cmp[k].lo == 20 && p->cmp[k].hi == 30,
          "deeper: [20, 30) (%u-%u)", p->cmp[k].lo, p->cmp[k].hi);
    p->state[k] = ICO_D179_LOST;
    p->takes[k] = 10;
    k = ico_d179_cmp_next(p);
    CHECK(k == idx("c_half4") && p->cmp[k].lo == 20 && p->cmp[k].hi == 25, "[20, 25) (%u-%u)",
          p->cmp[k].lo, p->cmp[k].hi);
    p->state[k] = ICO_D179_DONE;
    k = ico_d179_cmp_next(p);
    CHECK(k == idx("c_half5") && p->cmp[k].lo == 25 && p->cmp[k].hi == 30, "[25, 30) (%u-%u)",
          p->cmp[k].lo, p->cmp[k].hi);
    p->state[k] = ICO_D179_LOST;
    p->takes[k] = 5;
    CHECK(ico_d179_cmp_answer(p, words, sizeof(words)) == 1 &&
              strstr(words, "not a multiple of 4") != NULL &&
              strstr(words, "the 26-th to the 30-th") != NULL && strstr(words, "c_half5") != NULL,
          "the answer (%s)", words);
    k = ico_d179_cmp_next(p);
    CHECK(k == idx("c_half6") && p->cmp[k].lo == 25 && p->cmp[k].hi == 27, "[25, 27) (%u-%u)",
          p->cmp[k].lo, p->cmp[k].hi);
    p->state[k] = ICO_D179_DONE;
    CHECK(ico_d179_cmp_next(p) == -1, "the halves used up");

    /* the lists alone lost it: no draw from them is tried */
    ico_d179_new(p, BUILD);
    p->state[idx("c_none")] = ICO_D179_LOST;
    CHECK(ico_d179_cmp_next(p) == -1 && p->state[idx("c_one")] == ICO_D179_NA &&
              strstr(p->note[idx("c_one")], "no draw from them") != NULL,
          "after the lists' own loss (%s)", p->note[idx("c_one")]);
    /* the passing shape itself lost: nothing larger is run */
    ico_d179_new(p, BUILD);
    p->state[idx("c_none")] = ICO_D179_DONE;
    p->state[idx("c_one")] = ICO_D179_LOST;
    CHECK(ico_d179_cmp_next(p) == -1 && p->state[idx("c_all")] == ICO_D179_NA &&
              p->state[idx("c_half1")] == ICO_D179_NA,
          "after the one draw's loss");
    /* every split clean, every draw lost: the halves of every draw */
    ico_d179_new(p, BUILD);
    for (int i = idx("c_none"); i < idx("c_all"); i++) {
        p->state[i] = ICO_D179_DONE;
    }
    CHECK(ico_d179_cmp_next(p) == idx("c_all"), "every draw last");
    p->state[idx("c_all")] = ICO_D179_LOST;
    k = ico_d179_cmp_next(p);
    CHECK(k == idx("c_half1") && p->cmp[k].kind == ICO_D179_CMP_ALL && p->cmp[k].hi == 32,
          "an unknown count halves 64 (%u)", p->cmp[k].hi);
    /* nothing lost: the halves not needed, no answer */
    ico_d179_new(p, BUILD);
    for (int i = idx("c_none"); i <= idx("c_all"); i++) {
        p->state[i] = ICO_D179_DONE;
    }
    CHECK(ico_d179_cmp_next(p) == -1 && p->state[idx("c_half1")] == ICO_D179_NA,
          "clean: no halves");
    CHECK(ico_d179_cmp_answer(p, words, sizeof(words)) == 0 &&
              strstr(words, "no compaction sub-step lost") != NULL,
          "clean's words (%s)", words);
    free(p);
}

/* the live phase's numbers from made-up records: 25 a second with every
   tenth interval 80 ms, the GPU 30 ms, half the pictures followed */
static void testLive(void)
{
    IcoD179Live l;
    ico_d179_live_reset(&l);
    double t = 1000.0;
    for (int i = 0; i < 101; i++) {
        t += (i > 0 && i % 10 == 0) ? 80.0 : 40.0;
        ico_d179_live_add(&l, 1, t, 1, 30.0, 0, i % 2 == 0, i % 4 == 0, 0, i % 2 == 0 ? 1u : 0u);
    }
    ico_d179_live_add(&l, 0, 0.0, 0, 0.0, 0, 0, 0, 0, 0); /* not presented: no interval */
    IcoD179LiveRes r;
    memset(&r, 0, sizeof(r));
    r.step = 7;
    ico_d179_live_finish(&l, &r);
    CHECK(r.step == 7 && r.pictures == 101, "pictures %u", r.pictures);
    /* 100 intervals: 90 of 40 ms, 10 of 80 ms (i = 10, 20, ... 100) */
    CHECK(fabsf(r.ivMed - 40.0f) < 1e-3f && fabsf(r.ivMax - 80.0f) < 1e-3f, "intervals %.1f %.1f",
          (double)r.ivMed, (double)r.ivMax);
    CHECK(fabsf(r.stutter - 0.10f) < 1e-4f, "the stutters' share %.3f", (double)r.stutter);
    const double span = (90.0 * 40.0 + 10.0 * 80.0) / 1000.0;
    CHECK(fabs((double)r.seconds - span) < 1e-3 && fabs((double)r.rate - 100.0 / span) < 1e-3,
          "rate %.3f over %.3f s", (double)r.rate, (double)r.seconds);
    CHECK(fabsf(r.gpuMed - 30.0f) < 1e-3f, "GPU %.1f", (double)r.gpuMed);
    CHECK(r.followed == 51 && r.recRunning == 26 && r.overWrites == 51, "the gap %u %u %u",
          r.followed, r.recRunning, r.overWrites);
    char text[512];
    snprintf(r.extra, sizeof(r.extra), "the scene at 1x");
    (void)ico_d179_live_text(&r, text, sizeof(text));
    CHECK(strstr(text, "22.7 pictures a second over 4.4 s (101 pictures, 0 of them in between)") !=
                  NULL &&
              strstr(text,
                     "the intervals 40.0 ms median, 95 % under 80.0, longest 80.0, 10.0 % "
                     "over 1.5 times the median; GPU 30.0 ms a picture (30.0-30.0)") != NULL &&
              strstr(text, "of 51 pictures followed, 26 recorded and 0 handed over while the "
                           "picture before was unfinished, 51 writes") != NULL &&
              strstr(text, "(the scene at 1x)") != NULL,
          "the line: %s", text);
    /* kept and back from the file */
    IcoD179Progress *p = calloc(1, sizeof(*p)), *q = calloc(1, sizeof(*q));
    ico_d179_new(p, BUILD);
    r.step = (uint8_t)idx("live_res");
    ico_d179_live_keep(p, &r);
    ico_d179_live_keep(p, &r); /* run again: the newest, not twice */
    CHECK(p->nLive == 1, "kept once (%d)", p->nLive);
    char *buf = malloc(CAP);
    (void)ico_d179_write(p, buf, CAP);
    CHECK(ico_d179_parse(q, buf, BUILD) == 0 && q->nLive == 1 &&
              q->live[0].step == idx("live_res") && q->live[0].pictures == 101 &&
              fabsf(q->live[0].stutter - 0.10f) < 1e-4f &&
              strcmp(q->live[0].extra, "the scene at 1x") == 0,
          "the live result back");
    CHECK(ico_d179_live_left_ms(p) > 9.0 * ICO_D179_LIVE_MS, "ten configurations left");
    CHECK(strstr(ico_d179_live_words(ICO_D179_LIVE_FREE_TWO), "uncapped") != NULL, "the words");
    free(buf);
    free(p);
    free(q);
}

/* the answers' words from a planted run: a lost step with its breadcrumbs,
   an exact step that differs on one picture, a priced step's cost, the
   flat outputs' baseline differing, the pacing lines, the compaction's
   answer and the steps not run */
static void testSummary(void)
{
    IcoD179Progress *p = calloc(1, sizeof(*p));
    char *text = malloc(CAP);
    ico_d179_new(p, BUILD);
    p->starts = 3;
    p->handStarts = 1;
    p->selfStarts = 1;
    p->finished = 1;
    p->usedMs = 6.0 * 60000.0;
    p->nFrames = 2;
    p->frame[0].kind = ICO_D179_KIND_OTHER + 0; /* the title's opening */
    p->frame[1].kind = 5;                       /* bench_plan's boat */
    p->frame[1].baseHash[ICO_D179_G2] = 0x11;
    p->frame[1].baseHash[ICO_D179_G2B] = 0x22; /* every corner read: otherwise */
    p->frame[1].baseMs[ICO_D179_G1] = 88.0f;
    p->frame[1].baseMs[ICO_D179_G2] = 61.5f;
    const int narrow = idx("scopes_narrow");
    p->state[narrow] = ICO_D179_LOST;
    snprintf(p->note[narrow], sizeof(p->note[narrow]),
             "lost the device on picture 2 of 7; the graphics chip began pass #4100");
    const int occ = idx("occlusion"), crack = idx("crack_off");
    p->state[occ] = p->state[crack] = ICO_D179_DONE;
    IcoD179Res r;
    memset(&r, 0, sizeof(r));
    r.step = (uint8_t)occ;
    r.frame = 1;
    r.baseMs = 88.0f;
    r.varMs = 87.5f;
    r.lo = -0.8f;
    r.hi = -0.2f;
    r.gpuBase = 80.0f;
    r.gpuVar = 79.4f;
    r.outside = 0;
    r.compared = 9;
    r.differing = 3;
    r.pixels = 1200;
    ico_d179_result(p, &r);
    r.step = (uint8_t)crack;
    r.frame = 0;
    r.varMs = 80.0f;
    r.lo = -9.0f;
    r.hi = -7.0f;
    r.outside = 1;
    r.priced = 1;
    r.compared = r.differing = 0;
    ico_d179_result(p, &r);
    p->state[idx("c_one")] = ICO_D179_DONE;
    p->state[idx("c_aligned")] = ICO_D179_DONE;
    p->state[idx("c_unaligned")] = ICO_D179_LOST;
    IcoD179LiveRes lr;
    memset(&lr, 0, sizeof(lr));
    lr.step = (uint8_t)idx("live_orig_one");
    lr.rate = 24.9f;
    lr.gpuMed = 30.0f;
    ico_d179_live_keep(p, &lr);
    lr.step = (uint8_t)idx("live_res");
    lr.rate = 25.0f;
    lr.gpuMed = 18.0f;
    snprintf(lr.extra, sizeof(lr.extra), "the scene at 1x, not the player's size");
    ico_d179_live_keep(p, &lr);
    const size_t n = ico_d179_summary(p, text, CAP);
    CHECK(n > 0 && n < CAP, "written %zu", n);
    CHECK(strstr(text, "diag179 results: " BUILD "; 3 starts (1 by hand of at most 8, 1 by the app "
                       "of at most 32)") == text,
          "the head: %.120s", text);
    const char *a = strstr(text, "(a) what loses the device and where:\n"),
               *b = strstr(text, "(b) what changes the picture and why:\n"),
               *c = strstr(text, "(c) what each switch costs or saves"),
               *d = strstr(text, "(d) pacing"), *e = strstr(text, "(e) the vertex against");
    CHECK(a && b && c && d && e && a < b && b < c && c < d && d < e, "the answers in order");
    CHECK(strstr(text, "  scopes_narrow (the graphics chip's waits between passes made narrower; "
                       "the safe settings") != NULL &&
              strstr(text, "began pass #4100") != NULL,
          "the loss with its breadcrumb");
    CHECK(strstr(text, "  the answer: the index compaction loses the device with the draws whose "
                       "smallest drawn index value is not a multiple of 4 compacted") != NULL,
          "the compaction's answer");
    CHECK(strstr(text, "  occlusion (skipping what is hidden behind walls): differs on 1 of 1 "
                       "pictures, 3 of 9 compared (most 1200 pixels): the boat (stage 42) 3 of "
                       "9;") != NULL,
          "the picture's difference");
    CHECK(strstr(text, "the boat (stage 42): two start-time forms") != NULL &&
              strstr(text, "draws it otherwise than the vertex pre-pass on") != NULL,
          "the forms' difference");
    CHECK(strstr(text, "  crack_off (the fog's gap filling off (changes the picture)): the "
                       "title's opening 80.00 against 88.00 ms (-8.00, rounds -9.00 to -7.00, "
                       "outside; GPU 79.40 against 80.00);") != NULL,
          "the priced cost");
    CHECK(strstr(text,
                 "  occlusion (skipping what is hidden behind walls): the boat (stage 42) not "
                 "resolved: spread 0.60 ms against an effect of -0.50 ms") != NULL,
          "an effect inside its spread: not resolved");
    CHECK(strstr(text, "  live_orig_one (Frame rate Original, one picture on the graphics chip at "
                       "a time): 24.9 pictures a second") != NULL,
          "the pacing line");
    CHECK(strstr(text, "  the resolution step (the scene at 1x, not the player's size): GPU 18.0 "
                       "ms a picture against 30.0, 25.0 pictures a second against 24.9") != NULL,
          "the resolution step");
    CHECK(strstr(text, "  the boat (stage 42): 61.50 ms a picture with the vertex pre-pass, 88.00 "
                       "without") != NULL,
          "the pre-pass on and off");
    CHECK(strstr(text, "not run:\n  journey: to do\n") != NULL, "the steps not run");
    CHECK(strstr(text, "the vertex stores (not offered on this graphics chip)") != NULL,
          "the static answers");
    /* a run with nothing lost and nothing differing says so */
    ico_d179_new(p, BUILD);
    (void)ico_d179_summary(p, text, CAP);
    CHECK(strstr(text, "  no step lost the device\n") != NULL &&
              strstr(text, "  no step changed the picture where it must not\n") != NULL &&
              strstr(text, "(d) pacing (the first room held, each configuration 10 s):\n  not "
                           "measured\n") != NULL,
          "the empty run: %.400s", text);
    free(text);
    free(p);
}

static void testRoundTrip(void)
{
    IcoD179Progress *p = calloc(1, sizeof(*p)), *q = calloc(1, sizeof(*q));
    ico_d179_new(p, BUILD);
    const int step = ico_d179_step_index("occlusion");
    ico_d179_begin(p, 1, "a frame | with a bar\nand a line");
    ico_d179_end(p, 1, ICO_D179_DONE, "ran: 7 pictures", 1234.0, 1);
    ico_d179_end(p, step, ICO_D179_NA, "not on this device", 0.0, 0);
    p->nFrames = 1;
    p->frame[0].stage = 42;
    p->frame[0].kind = 5;
    p->frame[0].number = 9001;
    p->frame[0].bytes = 8123456;
    snprintf(p->frame[0].file, sizeof(p->frame[0].file), "frame-2.rddump");
    p->frame[0].baseHash[ICO_D179_G1] = 0xdeadbeefcafef00dull;
    p->frame[0].baseMs[ICO_D179_G1] = 88.5f;
    IcoD179Res r;
    memset(&r, 0, sizeof(r));
    r.step = (uint8_t)step;
    r.frame = 0;
    r.baseMs = 88.25f;
    r.varMs = 80.5f;
    r.lo = -9.0f;
    r.hi = -6.5f;
    r.gpuBase = 70.0f;
    r.gpuVar = 62.0f;
    r.outside = 1;
    r.compared = 8;
    r.differing = 2;
    r.pixels = 400;
    ico_d179_result(p, &r);
    char *text = malloc(CAP);
    const size_t n = ico_d179_write(p, text, CAP);
    CHECK(n > 0 && n < CAP && strstr(text, "end\n") != NULL, "written (%zu)", n);
    CHECK(strstr(text, "a frame   with a bar and a line") == NULL,
          "the inflight cleared at the end");
    CHECK(ico_d179_parse(q, text, BUILD) == 0, "parsed");
    CHECK(q->state[1] == ICO_D179_DONE && strcmp(q->note[1], "ran: 7 pictures") == 0,
          "step 1 back (%d %s)", q->state[1], q->note[1]);
    CHECK(q->state[step] == ICO_D179_NA, "step %d back", step);
    CHECK(fabs(q->usedMs - 1234.0) < 0.5, "used back (%.1f)", q->usedMs);
    CHECK(q->nFrames == 1 && q->frame[0].number == 9001 && q->frame[0].bytes == 8123456 &&
              strcmp(q->frame[0].file, "frame-2.rddump") == 0 &&
              q->frame[0].baseHash[ICO_D179_G1] == 0xdeadbeefcafef00dull &&
              fabsf(q->frame[0].baseMs[ICO_D179_G1] - 88.5f) < 0.01f,
          "the frame back");
    /* a kept frame's file name of two words comes back as one (the file's
       fields are words) */
    {
        IcoD179Progress *w = calloc(1, sizeof(*w)), *v = calloc(1, sizeof(*v));
        char *t2 = malloc(CAP);
        ico_d179_new(w, BUILD);
        w->nFrames = 1;
        snprintf(w->frame[0].file, sizeof(w->frame[0].file), "the fixture");
        w->frame[0].baseMs[ICO_D179_G2] = 61.5f;
        (void)ico_d179_write(w, t2, CAP);
        CHECK(ico_d179_parse(v, t2, BUILD) == 0 && v->nFrames == 1 &&
                  strcmp(v->frame[0].file, "the_fixture") == 0 &&
                  fabsf(v->frame[0].baseMs[ICO_D179_G2] - 61.5f) < 0.01f,
              "a two-word file name kept (%d frames)", v->nFrames);
        free(t2);
        free(w);
        free(v);
    }
    CHECK(q->nRes == 1 && q->res[0].step == step && fabsf(q->res[0].varMs - 80.5f) < 0.01f &&
              q->res[0].differing == 2 && q->res[0].pixels == 400 && q->res[0].outside == 1,
          "the result back");
    /* another build's file: a new run */
    CHECK(ico_d179_parse(q, text, "v0.11.17-rc10 (commit other)") == -1 && q->state[1] == 0 &&
              q->nRes == 0,
          "another build's file starts a new run");
    CHECK(ico_d179_parse(q, "not a progress file\n", BUILD) == -1, "not a progress file");
    /* a file cut short keeps what it held */
    text[n / 2] = '\0';
    CHECK(ico_d179_parse(q, text, BUILD) == 0, "a cut file parses");
    free(text);
    free(p);
    free(q);
}

/* a step that loses the device: the next start marks it, never runs it
   again, goes on after it */
static void testLoss(void)
{
    IcoD179Progress *p = calloc(1, sizeof(*p));
    s_file[0] = '\0';
    CHECK(start(p) == -1, "the first start: no file");
    CHECK(p->starts == 1 && ico_d179_group_now(p) == ICO_D179_G1, "group 1 first");
    const int j = ico_d179_next(p, ICO_D179_G1);
    CHECK(j == 0, "the journey first (%d)", j);
    ico_d179_begin(p, j, "the opening");
    ico_d179_end(p, j, ICO_D179_DONE, "7 pictures kept", 120000.0, 0);
    const int a = ico_d179_next(p, ICO_D179_G1);
    ico_d179_begin(p, a, "the kept pictures, picture 3 of 7, repeat 2");
    save(p); /* written before the step; then the process ends inside it */
    CHECK(start(p) == 1, "the next start marks one step lost");
    CHECK(p->state[a] == ICO_D179_LOST, "step %d lost (%d)", a, p->state[a]);
    CHECK(strstr(p->note[a], "picture 3 of 7, repeat 2") != NULL,
          "its note names what was in "
          "flight (%s)",
          p->note[a]);
    CHECK(p->inflight == -1, "nothing in flight now");
    const int b = ico_d179_next(p, ICO_D179_G1);
    CHECK(b > a, "the next step is after it (%d > %d)", b, a);
    CHECK(p->starts == 2 && p->asked == 1, "one reopen counted (%d %d)", p->starts, p->asked);
    /* the lost step is never run again: done the rest, nothing comes back */
    for (int k = ico_d179_next(p, ICO_D179_G1); k >= 0; k = ico_d179_next(p, ICO_D179_G1)) {
        CHECK(k != a, "the lost step came back");
        ico_d179_begin(p, k, "x");
        ico_d179_end(p, k, ICO_D179_DONE, NULL, 10.0, 1);
    }
    save(p);
    CHECK(start(p) == 0 && p->state[a] == ICO_D179_LOST, "still lost at a third start");
    free(p);
}

/* the app sent to the background inside a step and ended there: run again,
   at most twice; a third end inside it is a loss */
static void testBackground(void)
{
    IcoD179Progress *p = calloc(1, sizeof(*p));
    s_file[0] = '\0';
    (void)start(p);
    const int a = ico_d179_step_index("passes");
    p->state[0] = ICO_D179_DONE;
    for (int i = 1; i < a; i++) {
        p->state[i] = ICO_D179_DONE;
    }
    CHECK(ico_d179_next(p, ICO_D179_G1) == a, "passes next");
    ico_d179_begin(p, a, "picture 1");
    p->background = 1;
    save(p);
    CHECK(start(p) == 0 && p->state[a] == ICO_D179_PAUSED, "paused, not lost (%d)", p->state[a]);
    CHECK(ico_d179_next(p, ICO_D179_G1) == a, "run again");
    ico_d179_begin(p, a, "picture 1");
    p->background = 1;
    save(p);
    CHECK(start(p) == 1 && p->state[a] == ICO_D179_LOST, "the third time inside it: lost (%d)",
          p->state[a]);
    /* paused in the process (the app left the screen, the bench stopped) */
    const int b = ico_d179_next(p, ICO_D179_G1);
    ico_d179_begin(p, b, "y");
    ico_d179_end(p, b, ICO_D179_PAUSED, "the app left the screen", 5.0, 1);
    CHECK(ico_d179_next(p, ICO_D179_G1) == b, "a paused step runs again in the same start");
    free(p);
}

static void testCap(void)
{
    IcoD179Progress *p = calloc(1, sizeof(*p));
    char words[200];
    s_file[0] = '\0';
    (void)start(p);
    CHECK(ico_d179_ask_reopen(p, 2, words, sizeof(words)) == 1 &&
              strstr(words, "open it again") != NULL && strstr(words, "0 of at most 8") != NULL,
          "the first ask (%s)", words);
    /* starts by hand (no restart asked) count on the hand cap alone */
    for (int i = 0; i < ICO_D179_RESTARTS; i++) {
        save(p);
        (void)start(p);
    }
    CHECK(p->starts == ICO_D179_RESTARTS + 1 && p->handStarts == ICO_D179_RESTARTS &&
              p->selfStarts == 0,
          "starts %d (hand %d, self %d)", p->starts, p->handStarts, p->selfStarts);
    /* a start the app makes itself counts on its own bound */
    p->restartAsked = 1;
    save(p);
    (void)start(p);
    CHECK(p->selfStarts == 1 && p->handStarts == ICO_D179_RESTARTS && !p->restartAsked,
          "the app's own start (hand %d, self %d)", p->handStarts, p->selfStarts);
    CHECK(ico_d179_ask_reopen(p, 2, words, sizeof(words)) == 1, "the app may still start itself");
    p->selfStarts = ICO_D179_SELF_RESTARTS;
    CHECK(ico_d179_ask_reopen(p, 2, words, sizeof(words)) == 0, "past both: no ask (%s)", words);
    CHECK(p->finished && ico_d179_group_now(p) == -1, "the run ends at the cap");
    int n = 0;
    (void)ico_d179_steps(&n);
    for (int i = 0; i < n; i++) {
        CHECK(p->state[i] == ICO_D179_SKIPPED && strstr(p->note[i], "opened again") != NULL,
              "step %d skipped by the cap (%d)", i, p->state[i]);
    }
    free(p);
}

static void testBound(void)
{
    IcoD179Progress *p = calloc(1, sizeof(*p));
    ico_d179_new(p, BUILD);
    const int left = ico_d179_bench_left(p, ICO_D179_G1);
    CHECK(left > 5, "bench steps left %d", left);
    const double b0 = ico_d179_frame_budget(p, ICO_D179_G1, 7, 150000.0);
    /* the bound less the live reserve and the why's, over the frames left */
    const double want = (ICO_D179_BOUND_MS - 150000.0 - ICO_D179_WHY_RESERVE_MS) / (left * 7);
    const double clamp = want < ICO_D179_FRAME_LEAST_MS  ? ICO_D179_FRAME_LEAST_MS
                         : want > ICO_D179_FRAME_MOST_MS ? ICO_D179_FRAME_MOST_MS
                                                         : want;
    CHECK(fabs(b0 - clamp) < 1e-6, "the budget %.1f (want %.1f)", b0, clamp);
    const int s = ico_d179_step_index("occlusion");
    CHECK(!ico_d179_over_bound(p, s), "inside the bound");
    p->usedMs = ICO_D179_BOUND_MS;
    CHECK(ico_d179_over_bound(p, s), "past the bound a bench step is skipped");
    CHECK(!ico_d179_over_bound(p, 0), "the journey is not skipped by the bound");
    CHECK(ico_d179_frame_budget(p, ICO_D179_G1, 7, 0.0) == ICO_D179_FRAME_LEAST_MS,
          "past the bound the least");
    p->usedMs = 0.0;
    /* the preparation counted for every start to come: one a part (five),
       the cold figure until a start measured its own */
    int parts = 0;
    (void)ico_d179_part_of(0, &parts);
    const double e = ico_d179_estimate_ms(p, 7, 0.0, 1);
    CHECK(e > ICO_D179_JOURNEY_MS + parts * ICO_D179_PREPARE_MS && e < 60.0 * 60000.0,
          "the estimate %.0f", e);
    const double later = ico_d179_estimate_ms(p, 7, 0.0, 0);
    CHECK(fabs((e - later) - (ICO_D179_PREPARE_MS + ICO_D179_BOOT_MS)) < 1.0,
          "this start's own boot and preparation (%.0f)", e - later);
    p->prepMs = 60000.0;
    const double warm = ico_d179_estimate_ms(p, 7, 0.0, 0);
    CHECK(fabs((later - warm) - (parts - 1) * (ICO_D179_PREPARE_MS - 60000.0)) < 1.0,
          "the measured preparation for each start to come (%.0f)", later - warm);
    free(p);
}

static void testSkip(void)
{
    IcoD179Progress *p = calloc(1, sizeof(*p));
    ico_d179_new(p, BUILD);
    p->state[0] = ICO_D179_DONE;
    ico_d179_skip_rest(p, "not run: the player ended the test");
    CHECK(p->finished && p->state[0] == ICO_D179_DONE && p->state[1] == ICO_D179_SKIPPED,
          "skipped the rest");
    CHECK(ico_d179_group_now(p) == -1, "nothing left");
    int place = 0, total = 0;
    ico_d179_new(p, BUILD);
    ico_d179_end(p, 2, ICO_D179_NA, "x", 0.0, 0);
    ico_d179_place(p, 3, &place, &total);
    int n = 0;
    (void)ico_d179_steps(&n);
    CHECK(place == 3 && total == n - 1, "step 4's place %d of %d (one not applicable)", place,
          total);
    free(p);
}

static void testPick(void)
{
    static const int st[ICO_D179_PICK_STAGES] = {1, 41, 42, 43, 45, 40, 3};
    IcoD179Pick k;
    ico_d179_pick_init(&k, st, 1);
    uint32_t f = 1;
    /* the title's menus are not the opening */
    for (int i = 0; i < 200; i++) {
        CHECK(ico_d179_pick_picture(&k, 1, 0, 5000, f++) == -1, "a menu picture armed");
    }
    /* the opening: the 120th picture with enough triangles arms slot 0 */
    int got = -1;
    for (int i = 0; i < 119; i++) {
        got = ico_d179_pick_picture(&k, 1, 1, 4000, f++);
    }
    CHECK(got == -1, "119 pictures arm nothing");
    got = ico_d179_pick_picture(&k, 1, 1, 4000, f++);
    CHECK(got == 0 && k.armedFrame == f - 1, "the 120th arms the title (%d)", got);
    ico_d179_pick_done(&k, 1);
    CHECK(k.done[0], "the title kept");
    /* a fade (few triangles) after the settle does not arm */
    for (int i = 0; i < 119; i++) {
        (void)ico_d179_pick_picture(&k, 41, 0, 10000, f++);
    }
    CHECK(ico_d179_pick_picture(&k, 41, 0, 100, f++) == -1, "a fade picture arms nothing");
    CHECK(ico_d179_pick_picture(&k, 41, 0, 6000, f++) == 1, "a heavy one arms the ride in");
    ico_d179_pick_done(&k, 1);
    /* the boat: the most triangles so far only */
    for (int i = 0; i < 149; i++) {
        (void)ico_d179_pick_picture(&k, 42, 0, 50000 + i, f++);
    }
    CHECK(ico_d179_pick_picture(&k, 42, 0, 40000, f++) == -1, "the boat below its most");
    CHECK(ico_d179_pick_picture(&k, 42, 0, 60000, f++) == 2, "the boat at its most");
    ico_d179_pick_done(&k, 1);
    /* a hall: refused (neither model drawn): the arm moves on */
    for (int i = 0; i < 30; i++) {
        got = ico_d179_pick_picture(&k, 43, 0, 9000, f++);
    }
    CHECK(got == 3 && k.named[3], "the hall armed after 30, its models to check");
    ico_d179_pick_done(&k, 0);
    CHECK(!k.done[3] && k.armed == -1, "refused: not done");
    CHECK(ico_d179_pick_picture(&k, 43, 0, 9000, f++) == 3, "the next picture arms it again");
    /* a stage change drops the arm */
    CHECK(ico_d179_pick_picture(&k, 45, 0, 9000, f++) == -1 && k.armed == -1,
          "the arm dropped at the next stage");
    CHECK(!ico_d179_pick_complete(&k), "not every slot kept");
    CHECK(strcmp(ico_d179_pick_words(2), "the boat (stage 42)") == 0, "the boat's words");
    /* a stage the disc has not is passed */
    static const int st2[ICO_D179_PICK_STAGES] = {1, -1, 42, 43, 45, 40, 3};
    ico_d179_pick_init(&k, st2, 1);
    CHECK(k.done[1], "a stage the disc has not counts as passed");
}

static void testJourney(void)
{
    IcoD179Layouts l;
    memset(&l, 0, sizeof(l));
    l.stageTitle = 1;
    l.layoutScene = 7;
    l.layoutTitleContinue = 12;
    l.layoutTitleNew = 13;
    l.layoutVibe = 9;
    l.layoutLoadFiles = 30;
    l.layoutPause = 57;
    l.layoutNewGame = 80;
    l.layoutMcFiles = 14;
    l.layoutLoad = 25;
    l.layoutQuit = 66;
    l.padConfirm = 0x0040;
    l.padBack = 0x0010;
    /* the cases below: the cursor not readable (the rotation), every screen
       taking presses; the cursor read is its own case at the end */
    l.menuItem = -1;
    l.inputReady = -1;
    l.itemContinue = 49;
    l.itemNew = 50;
    IcoD179Journey j;
    ico_d179_journey_init(&j);
    const char *why = NULL;
    double t = 0.0;
    /* the title's opening: nothing until its frame is kept, then START
       after ICO_D179_J_OPENING_MS more */
    CHECK(ico_d179_journey_press(&j, &l, 1, 7, 3, 0, t, &why) == 0, "the opening plays");
    CHECK(ico_d179_journey_press(&j, &l, 1, 7, 3, ICO_D179_J_TITLE_KEPT, t, &why) == 0,
          "kept: it plays on a while");
    t += ICO_D179_J_OPENING_MS + 1.0;
    CHECK(ico_d179_journey_press(&j, &l, 1, 7, 3, ICO_D179_J_TITLE_KEPT, t, &why) ==
              ICO_D179_PAD_START,
          "then START");
    /* the menu: confirm where the cursor is, a gap between */
    t += 100.0;
    CHECK(ico_d179_journey_press(&j, &l, 1, 12, 3, 1, t, &why) == 0, "the gap");
    t += 1000.0;
    CHECK(ico_d179_journey_press(&j, &l, 1, 12, 3, 1, t, &why) == 0x0040, "confirm as it is");
    /* the cursor was on Continue: back, then Down and confirm */
    t += 1000.0;
    CHECK(ico_d179_journey_press(&j, &l, 1, 30, 3, 1, t, &why) == 0x0010, "back from Continue");
    t += 1000.0;
    CHECK(ico_d179_journey_press(&j, &l, 1, 12, 3, 1, t, &why) == ICO_D179_PAD_DOWN, "down");
    t += 1000.0;
    CHECK(ico_d179_journey_press(&j, &l, 1, 12, 3, 1, t, &why) == 0x0040, "confirm");
    /* the cursor went to Settings: back, then Up and confirm */
    l.settingsOpen = 1;
    t += 1000.0;
    CHECK(ico_d179_journey_press(&j, &l, 1, 12, 3, 1, t, &why) == 0x0010, "back from Settings");
    l.settingsOpen = 0;
    t += 1000.0;
    CHECK(ico_d179_journey_press(&j, &l, 1, 12, 3, 1, t, &why) == ICO_D179_PAD_UP, "up");
    t += 1000.0;
    CHECK(ico_d179_journey_press(&j, &l, 1, 12, 3, 1, t, &why) == 0x0040, "confirm");
    /* a boot sign: LEFT, confirm, START in turn */
    {
        IcoD179Journey b;
        ico_d179_journey_init(&b);
        double u = 0.0;
        CHECK(ico_d179_journey_press(&b, &l, 1, 2, 3, 0, u, &why) == ICO_D179_PAD_LEFT, "LEFT");
        u += 2500.0;
        CHECK(ico_d179_journey_press(&b, &l, 1, 2, 3, 0, u, &why) == 0x0040, "confirm");
        u += 2500.0;
        CHECK(ico_d179_journey_press(&b, &l, 1, 2, 3, 0, u, &why) == ICO_D179_PAD_START, "START");
    }
    /* the menu seen: the card check (a screen not known here), its file
       lists, the load and the quit question get Back alone, never a confirm
       (no save can be loaded) */
    {
        static const int back[] = {20, 22, 23, 17, 14, 19, 25, 66, 2};
        for (unsigned k = 0; k < sizeof(back) / sizeof(back[0]); k++) {
            t += 1000.0;
            const int w = ico_d179_journey_press(&j, &l, 1, back[k], 3, 1, t, &why);
            CHECK(w == 0x0010, "screen %d after the menu: Back alone (%04x)", back[k], (unsigned)w);
        }
    }
    t += 1000.0;
    CHECK(ico_d179_journey_press(&j, &l, 1, 9, 3, 1, t, &why) == 0x0040, "the vibration choice");
    t += 1000.0;
    CHECK(ico_d179_journey_press(&j, &l, 1, 80, 3, 1, t, &why) == ICO_D179_PAD_START,
          "the New Game screen's start");
    /* the scenes play themselves */
    t += 1000.0;
    CHECK(ico_d179_journey_press(&j, &l, 42, 7, 3, 1, t, &why) == 0 && j.phase == ICO_D179_J_PLAY,
          "nothing pressed in the boat");
    t += 5000.0;
    CHECK(ico_d179_journey_press(&j, &l, 3, 60, 3, 1, t, &why) == 0, "the room before its frame");
    CHECK(ico_d179_journey_press(&j, &l, 3, 60, 3, 3, t, &why) == ICO_D179_PAD_START &&
              why != NULL && strstr(why, "pause") != NULL,
          "the room kept: the pause");
    t += 100.0;
    CHECK(ico_d179_journey_press(&j, &l, 3, 57, 3, 3, t, &why) == 0 && j.phase == ICO_D179_J_PAUSED,
          "paused: nothing more");
    /* the cursor read (NH1): nothing during the fade or the card check,
       Down from Continue, Up where a Down did not move it, confirm on New
       Game alone, a confirm that went the Continue way counted and Back */
    {
        IcoD179Journey c;
        ico_d179_journey_init(&c);
        double u = 0.0;
        l.menuItem = 49;
        l.inputReady = 0;
        CHECK(ico_d179_journey_press(&c, &l, 1, 12, 3, 1, u, &why) == 0, "the fade: nothing");
        l.inputReady = 1;
        u += 1000.0;
        CHECK(ico_d179_journey_press(&c, &l, 1, 12, 3, 1, u, &why) == ICO_D179_PAD_DOWN,
              "on Continue: down");
        u += 1000.0;
        CHECK(ico_d179_journey_press(&c, &l, 1, 12, 3, 1, u, &why) == ICO_D179_PAD_UP,
              "the down did not move it: up");
        l.menuItem = 50;
        u += 1000.0;
        CHECK(ico_d179_journey_press(&c, &l, 1, 12, 3, 1, u, &why) == 0x0040 && c.confirmNew,
              "on New Game: confirm");
        u += 1000.0;
        l.menuItem = -1;
        CHECK(ico_d179_journey_press(&c, &l, 1, 20, 3, 1, u, &why) == 0x0010 &&
                  c.wrongConfirms == 1,
              "the confirm went the Continue way: counted, Back");
        l.menuItem = 49;
        l.inputReady = 1;
        for (int m = 0; m < ICO_D179_J_MENU_MOVES + 2; m++) {
            u += 1000.0;
            (void)ico_d179_journey_press(&c, &l, 1, 12, 3, 1, u, &why);
        }
        CHECK(c.menuFailed && ico_d179_journey_press(&c, &l, 1, 12, 3, 1, u + 1000.0, &why) == 0,
              "the moves used up: the fallback's, nothing more pressed");
        l.menuItem = -1;
        l.inputReady = -1;
    }
}

/* G4: the release's own start: its tests on, the compaction drawn from the
   start, the breadcrumbs from the first pass; G3 keeps the twins off and G2
   the compaction off (the two companions) */
static int s_envArmed, s_envVia, s_envScenes;

static const char *envOf(int g, const char *key)
{
    const char *kv[64][2];
    static IcoD179Progress ep;
    ico_d179_new(&ep, BUILD);
    ep.armed[ico_d179_step_index("g4_start")] = (uint8_t)s_envArmed;
    ep.viaRide = s_envVia;
    if (s_envScenes) {
        for (int sl = 0; sl < ICO_D179_PICK_STAGES; sl++) {
            ep.frame[ep.nFrames].kind = sl == 2   ? ICO_BENCH_BOAT
                                        : sl == 3 ? ICO_BENCH_HALL43
                                        : sl == 4 ? ICO_BENCH_HALL45
                                        : sl == 6 ? ICO_BENCH_ROOM3
                                                  : ICO_D179_KIND_OTHER + sl;
            ep.nFrames++;
        }
    }
    const int n = ico_d179_group_env(&ep, g, 0, "41", "3", kv, 64);
    for (int i = 0; i < n; i++) {
        if (strcmp(kv[i][0], key) == 0) {
            return kv[i][1] ? kv[i][1] : "(unset)";
        }
    }
    return "(absent)";
}

static void testG4(void)
{
    CHECK(idx("g4_start") >= 0 && ico_d179_steps(NULL)[idx("g4_start")].group == ICO_D179_G4 &&
              ico_d179_steps(NULL)[idx("g4_start")].kind == ICO_D179_K_START,
          "g4_start is G4's start");
    CHECK(idx("g4_start") < idx("g3_start"), "G4 before G3's bisection");
    s_envArmed = 0;
    CHECK(strcmp(envOf(ICO_D179_G4, "ICO_D179_CMP_START"), "1") == 0 &&
              strcmp(envOf(ICO_D179_G4, "ICO_D179_CRUMBS_START"), "(unset)") == 0 &&
              strcmp(envOf(ICO_D179_G4, "ICO_RD_VU_COMPACT_ARM"), "form") == 0 &&
              strcmp(envOf(ICO_D179_G4, "ICO_RD_VU_NODISCARD"), "(unset)") == 0,
          "G4's first run: tests on, compaction from the start, no breadcrumbs");
    s_envArmed = 1;
    CHECK(strcmp(envOf(ICO_D179_G4, "ICO_D179_CRUMBS_START"), "1") == 0,
          "G4's run with the breadcrumbs: from the first pass");
    s_envArmed = 0;
    CHECK(strcmp(envOf(ICO_D179_G3, "ICO_D179_CMP_START"), "(unset)") == 0 &&
              strcmp(envOf(ICO_D179_G3, "ICO_RD_VU_NODISCARD"), "0") == 0,
          "G3: the compaction without the twins");
    CHECK(strcmp(envOf(ICO_D179_G2, "ICO_D179_CMP_START"), "(unset)") == 0 &&
              strcmp(envOf(ICO_D179_G2, "ICO_RD_VU_NODISCARD"), "(unset)") == 0,
          "G2: the twins without the compaction");
    /* the menu's fallback: every part starts at the ride in (the title
       cannot be relied on to hold still or to start the game) */
    CHECK(strcmp(envOf(ICO_D179_G1, "ICO_START_STAGE"), "(unset)") == 0, "no fallback: unset");
    s_envVia = 1;
    CHECK(strcmp(envOf(ICO_D179_G1, "ICO_START_STAGE"), "41") == 0 &&
              strcmp(envOf(ICO_D179_G2, "ICO_START_STAGE"), "41") == 0 &&
              strcmp(envOf(ICO_D179_G4, "ICO_START_STAGE"), "41") == 0,
          "the fallback: every part at the ride in");
    CHECK(strcmp(envOf(-1, "ICO_START_STAGE"), "(unset)") == 0,
          "the end screen's start does not start the game");
    s_envVia = 0;
    /* the scenes kept: every part but G4 boots at the first room (no second
       journey through the opening), G4 at the title as the release */
    s_envScenes = 1;
    CHECK(strcmp(envOf(ICO_D179_G2, "ICO_START_STAGE"), "3") == 0 &&
              strcmp(envOf(ICO_D179_G3, "ICO_START_STAGE"), "3") == 0 &&
              strcmp(envOf(ICO_D179_G4, "ICO_START_STAGE"), "(unset)") == 0 &&
              strcmp(envOf(-1, "ICO_START_STAGE"), "(unset)") == 0,
          "the room boot for the parts after the opening's");
    s_envScenes = 0;
}

/* the breadcrumbs' two runs: the narrow scopes, G4's start and each
   compaction sub-step lost without them run again with them, the answer the
   first run's; a judge's subject does not (it is its own answer); a second
   run only beyond the starts by hand kept for the first answers */
static void testCrumbRuns(void)
{
    IcoD179Progress *p = calloc(1, sizeof(*p));
    s_file[0] = '\0';
    (void)start(p);
    const int sn = idx("scopes_narrow");
    ico_d179_begin(p, sn, "frame 1");
    p->restartAsked = 1; /* the process survived: the app starts itself */
    save(p);
    CHECK(start(p) == 1 && p->state[sn] == ICO_D179_TODO && p->armed[sn] == 1 &&
              strstr(p->note[sn], "without the breadcrumbs") != NULL && p->selfStarts == 1 &&
              p->handStarts == 0,
          "the first loss: again with them (%d %s)", p->state[sn], p->note[sn]);
    /* back from the file */
    save(p);
    p->restartAsked = 1;
    save(p);
    (void)start(p);
    CHECK(p->armed[sn] == 1, "armed kept in the file");
    CHECK(ico_d179_end(p, sn, ICO_D179_DONE, "4 pictures", 1.0, 1) == ICO_D179_LOST &&
              strstr(p->note[sn], "ran clean") != NULL &&
              strstr(p->note[sn], "without the breadcrumbs") != NULL,
          "clean with them: still lost, said why (%s)", p->note[sn]);
    /* a judge's subject: no second run, its own answer */
    const int ab = idx("ab_zero");
    CHECK(ico_d179_end(p, ab, ICO_D179_LOST, "picture 2", 1.0, 1) == ICO_D179_LOST &&
              !p->armed[ab] && strstr(p->note[ab], "the subject itself is the answer") != NULL,
          "a subject loses once (%s)", p->note[ab]);
    /* a compaction sub-step: again with them, both runs in the note */
    const int ca = idx("c_aligned");
    CHECK(ico_d179_end(p, ca, ICO_D179_LOST, "picture 2", 0.0, 0) == ICO_D179_TODO && p->armed[ca],
          "a compaction sub-step's loss: again with them");
    CHECK(ico_d179_end(p, ca, ICO_D179_LOST, "pass #12 began", 0.0, 0) == ICO_D179_LOST &&
              strstr(p->note[ca], "picture 2") != NULL && strstr(p->note[ca], "pass #12") != NULL,
          "both runs in the note (%s)", p->note[ca]);
    /* G4's start: again with them, its env says so */
    const int g4 = idx("g4_start");
    CHECK(ico_d179_end(p, g4, ICO_D179_LOST, "the start", 0.0, 0) == ICO_D179_TODO &&
              ico_d179_group_armed(p, ICO_D179_G4),
          "G4's start again with them");
    /* the starts by hand short: no second run (kept for the first answers) */
    IcoD179Progress *q = calloc(1, sizeof(*q));
    ico_d179_new(q, BUILD);
    q->handStarts = 3; /* 5 left: under the 6 kept (G4 1, G3's least 5) + 1 */
    CHECK(ico_d179_end(q, sn, ICO_D179_LOST, "y", 0.0, 0) == ICO_D179_LOST &&
              strstr(q->note[sn], "kept for the parts") != NULL,
          "no second run when the kept starts would go (%s)", q->note[sn]);
    /* stage 1 is never cut to keep starts by hand: G4 and the compaction's
       first sub-steps come right after it (the run's order), so a start in
       G1 with few starts by hand left still runs G1 */
    ico_d179_new(q, BUILD);
    q->starts = 4;
    q->handStarts = 3; /* this start by hand: 4 left after it, 6 kept */
    IcoD179Start st;
    ico_d179_start(q, &st);
    CHECK(st.group == ICO_D179_G1 && q->state[idx("journey")] == ICO_D179_TODO,
          "stage 1 runs with few starts by hand left (group %d, the journey %d)", st.group,
          q->state[idx("journey")]);
    CHECK(ico_d179_hand_reserve(q) == ICO_D179_G4_RESERVE + 5, "kept %d", ico_d179_hand_reserve(q));
    free(q);
    free(p);
}

/* ------------------------------------------------ the run's bound

   A model of the whole run over process starts, the window's order (and
   the host tool's): ico_d179_start, the part's start step, the steps by
   ico_d179_step_pick, the part's end by ico_d179_part_end.  The window
   writes the file after each begin and end and at the part's end, so what
   a dying start leaves is the state at its death: the model writes it then
   (and at the part's end) and reads it again at each start, the only state
   a start carries over.  Each execution of a step (a part's start step
   too) meets an event: it ends, the device is lost inside it (the process
   dies), or the app is ended in the background inside it.  Every start is
   made (by the app itself or by hand). */
/* EV_LOSS: the process dies with the device (the next start by hand);
   EV_SELF: the process survives the loss and starts itself again */
enum { EV_OK, EV_LOSS, EV_BG, EV_SELF };

/* every run of a risky step meets this event (0: the pattern's alone);
   s_simDeep: but the parts' own starts (G4's aside), c_none and c_one run
   clean (the bisection's deepest path: the worst case of the app's starts) */
static int s_simRisky, s_simDeep;

#define SIM_EXECS 128

static char s_sim[CAP];

static int simEvent(const uint8_t *ev, int *at, int step)
{
    const int e = *at < SIM_EXECS ? ev[*at] : EV_OK;
    (*at)++;
    if (s_simRisky && step >= 0 && ico_d179_steps(NULL)[step].risky) {
        const IcoD179Step *t = &ico_d179_steps(NULL)[step];
        const int spare = s_simDeep && ((t->kind == ICO_D179_K_START && t->group != ICO_D179_G4) ||
                                        step == ico_d179_step_index("c_none") ||
                                        step == ico_d179_step_index("c_one"));
        return spare ? e : s_simRisky;
    }
    return e;
}

/* what a start can advance: the steps ended and the tries made */
static uint32_t simMeasure(const IcoD179Progress *p)
{
    uint32_t m = 0;
    for (int i = 0; i < p->nSteps; i++) {
        m += p->tries[i];
        m += p->state[i] != ICO_D179_TODO && p->state[i] != ICO_D179_PAUSED &&
             p->state[i] != ICO_D179_RUNNING;
    }
    return m;
}

/* the starts the run took, -1 a property broken (why says which); *execs
   the step executions it made */
static int simRun(const uint8_t *ev, int *execs, char *why, size_t cap)
{
    static IcoD179Progress p;
    int at = 0;
    uint32_t last = 0;
    s_sim[0] = '\0';
    for (int starts = 1; starts <= ICO_D179_RESTARTS + ICO_D179_SELF_RESTARTS + 3; starts++) {
        if (ico_d179_parse(&p, s_sim, BUILD) != 0) {
            ico_d179_new(&p, BUILD);
        }
        IcoD179Start st;
        ico_d179_start(&p, &st);
        /* the window writes the file right after the start's decisions
           (window_diag179_env's save, diag179_seq_env's write): the start
           that only ends the run leaves its end on the disc too */
        (void)ico_d179_write(&p, s_sim, sizeof(s_sim));
        *execs = at;
        if (st.group < 0) {
            if (!p.finished || p.ends != 1 || ico_d179_group_now(&p) >= 0) {
                snprintf(why, cap,
                         "start %d ran no part but the run did not end through ico_d179_finish "
                         "once (finished %d, ends %d)",
                         starts, p.finished, p.ends);
                return -1;
            }
            return starts;
        }
        if (p.finished || p.ends != 0) {
            snprintf(why, cap, "start %d runs part %d of an ended run", starts, st.group);
            return -1;
        }
        if (st.ask || st.gate) {
            /* the window's screens, answered as the player's tap (go on,
               share): in this process where the part has no start-up test
               of its own, else the app starts again (window_diag179.c
               go_on) and this start ran nothing */
            if (st.ask) {
                ico_d179_stopped_answer(&p, 1);
            }
            if (!ico_d179_gate_open(&p, st.group)) {
                ico_d179_gate_mark(&p, ICO_D179_GATE_SHARED);
            }
            if (ico_d179_group_start(st.group) >= 0) {
                ico_d179_mark_ended(&p);
                p.restartAsked = ico_d179_may_restart(&p);
                (void)ico_d179_write(&p, s_sim, sizeof(s_sim));
                continue;
            }
            ico_d179_start_go(&p, &st);
        }
        if (ico_d179_group_running(&p) != st.group) {
            snprintf(why, cap, "start %d: the running part %d is not the start's %d", starts,
                     ico_d179_group_running(&p), st.group);
            return -1;
        }
        const uint32_t m = simMeasure(&p);
        if (starts > 1 && m <= last) {
            snprintf(why, cap, "start %d (part %d) did not advance: measure %u then %u", starts,
                     st.group, (unsigned)last, (unsigned)m);
            return -1;
        }
        last = m;
        int died = 0;
        const int st0 = ico_d179_group_start(st.group);
        if (st0 >= 0 && p.state[st0] == ICO_D179_RUNNING) {
            const int e = simEvent(ev, &at, st0);
            if (e == EV_OK) {
                ico_d179_end(&p, st0, ICO_D179_DONE, "started", 0.0, 0);
            } else {
                p.background = e == EV_BG;
                p.restartAsked = e == EV_SELF && ico_d179_may_restart(&p);
                p.inflight = st0;
                if (e == EV_SELF) {
                    ico_d179_mark_ended(&p); /* the loss handler's restart: an end */
                }
                died = 1;
            }
        }
        for (int picks = 0; !died; picks++) {
            if (picks > ICO_D179_STEPS_MAX * 2) {
                snprintf(why, cap, "start %d: the part's steps did not end", starts);
                return -1;
            }
            const int step = ico_d179_step_pick(&p, st.group);
            if (step < 0) {
                break;
            }
            if (ico_d179_steps(NULL)[step].group != st.group ||
                !(p.state[step] == ICO_D179_TODO || p.state[step] == ICO_D179_PAUSED)) {
                snprintf(why, cap, "start %d: step %s picked outside part %d or not open", starts,
                         ico_d179_steps(NULL)[step].id, st.group);
                return -1;
            }
            ico_d179_begin(&p, step, "the model");
            const int e = simEvent(ev, &at, step);
            if (e != EV_OK) {
                p.background = e == EV_BG;
                p.restartAsked = e == EV_SELF && ico_d179_may_restart(&p);
                if (e == EV_SELF) {
                    ico_d179_mark_ended(&p);
                }
                died = 1;
                break;
            }
            if (ico_d179_steps(NULL)[step].kind == ICO_D179_K_CMP) {
                p.takes[step] = 40u; /* the widths the halves cut */
            }
            ico_d179_end(&p, step, ICO_D179_DONE, "ran", 0.0, 0);
        }
        int next = 0;
        if (!died) {
            char words[ICO_D179_NOTE];
            next = ico_d179_part_end(&p, words, sizeof(words));
            /* stage 1's end: its results shared before the next part (the
               window's share screen, in this process) */
            if (next >= 0 && !ico_d179_gate_open(&p, next)) {
                ico_d179_gate_mark(&p, ICO_D179_GATE_SHARED);
            }
            /* the window starts the next part itself where it may */
            p.restartAsked = next >= 0 && ico_d179_may_restart(&p);
            ico_d179_mark_ended(&p);
        }
        (void)ico_d179_write(&p, s_sim, sizeof(s_sim));
        *execs = at;
        if (next < 0) {
            /* read back as the next start would: the end is on the disc */
            static IcoD179Progress q;
            if (ico_d179_parse(&q, s_sim, BUILD) != 0 || !q.finished || q.ends != 1 ||
                ico_d179_group_now(&q) >= 0) {
                snprintf(why, cap,
                         "start %d: the run ended without ico_d179_finish once, or with steps "
                         "open (finished %d, ends %d)",
                         starts, q.finished, q.ends);
                return -1;
            }
            return starts;
        }
    }
    snprintf(why, cap, "the run did not end in %d starts",
             ICO_D179_RESTARTS + ICO_D179_SELF_RESTARTS + 3);
    return -1;
}

/* the answers kept first (round 8's order): G1's base, G4's start, G3's
   start, and each of c_none, c_one, c_aligned, c_unaligned that its
   predecessor left to run (a lost one closes those after it, an answer);
   what was reached printed; 0 when one was not */
static int simReserved(const IcoD179Progress *q, const char *what)
{
    static const char *const ids[] = {"base_self", "g4_start",  "g3_start",   "c_none",
                                      "c_one",     "c_aligned", "c_unaligned"};
    char line[512];
    int at = 0, ok = 1;
    for (int k = 0; k < 7; k++) {
        const int i = ico_d179_step_index(ids[k]);
        const int st = q->state[i];
        const int answered = st == ICO_D179_DONE || st == ICO_D179_LOST;
        /* a sub-step closed by its predecessor's loss (or by its part's
           lost start) is that loss's answer, not one cut by the caps */
        const int closed = st == ICO_D179_NA && strstr(q->note[i], "not reached") == NULL &&
                           strstr(q->note[i], "opened again") == NULL;
        ok &= answered || (k >= 3 && closed);
        at += snprintf(line + at, sizeof(line) - (size_t)at, "%s%s %s", k ? ", " : "", ids[k],
                       ico_d179_state_word(st));
    }
    printf("the run's bound: %s: reached %s\n", what, line);
    return ok;
}

/* the last modelled run's starts by hand and by the app (from its file) */
static void simSplit(int *hand, int *self)
{
    static IcoD179Progress q;
    if (ico_d179_parse(&q, s_sim, BUILD) == 0) {
        *hand = q.handStarts;
        *self = q.selfStarts;
    }
}

static void testRunBound(void)
{
    static uint8_t ev[SIM_EXECS];
    char why[160];
    int runs = 0, worst = 0, bad = 0, clean = 0, worstHand = 0, worstSelf = 0;
    char worstWhat[96] = "";
    memset(ev, EV_OK, sizeof(ev));
    const int n0 = simRun(ev, &clean, why, sizeof(why));
    CHECK(n0 > 0 && clean > 0 && clean < SIM_EXECS, "the clean run: %d starts, %d executions (%s)",
          n0, clean, n0 < 0 ? why : "");
    /* every pattern of one or two events (losses or background ends) at
       the clean run's executions (and the few more a loss adds) */
    const int span = clean + 4 < SIM_EXECS ? clean + 4 : SIM_EXECS;
    for (int a = 0; a < span && bad < 3; a++) {
        for (int b = a; b < span && bad < 3; b++) {
            for (int ea = EV_LOSS; ea <= EV_SELF; ea++) {
                for (int eb = EV_LOSS; eb <= EV_SELF; eb++) {
                    if (b == a && eb != EV_LOSS) {
                        continue; /* one event: b == a stands for none */
                    }
                    memset(ev, EV_OK, sizeof(ev));
                    ev[a] = (uint8_t)ea;
                    if (b != a) {
                        ev[b] = (uint8_t)eb;
                    }
                    int execs = 0;
                    const int n = simRun(ev, &execs, why, sizeof(why));
                    runs++;
                    if (n < 0) {
                        CHECK(0, "events at %d (%d) and %d (%d): %s", a, ea, b, eb, why);
                        bad++;
                    }
                    if (n > worst) {
                        simSplit(&worstHand, &worstSelf);
                        snprintf(worstWhat, sizeof(worstWhat), "events at %d (%d) and %d (%d)", a,
                                 ea, b, eb);
                    }
                    worst = n > worst ? n : worst;
                }
            }
        }
    }
    /* every k-th execution an event (a loss, a background end, the two in
       turn): the cap reached */
    for (int k = 1; k <= ICO_D179_RESTARTS + 3; k++) {
        for (int kind = 0; kind < 4; kind++) {
            for (int i = 0; i < SIM_EXECS; i++) {
                const int turn = (i / k) % 2 ? EV_BG : EV_LOSS;
                ev[i] = (uint8_t)(i % k != 0  ? EV_OK
                                  : kind == 0 ? EV_LOSS
                                  : kind == 1 ? EV_BG
                                  : kind == 2 ? EV_SELF
                                              : turn);
            }
            int execs = 0;
            const int n = simRun(ev, &execs, why, sizeof(why));
            runs++;
            CHECK(n >= 0, "every %d-th execution an event of kind %d: %s", k, kind, why);
            if (n > worst) {
                simSplit(&worstHand, &worstSelf);
                snprintf(worstWhat, sizeof(worstWhat), "an event of kind %d at every %d-th", kind,
                         k);
            }
            worst = n > worst ? n : worst;
        }
    }
    CHECK(worst <= ICO_D179_RESTARTS + ICO_D179_SELF_RESTARTS + 2,
          "a run took %d starts (at most %d)", worst,
          ICO_D179_RESTARTS + ICO_D179_SELF_RESTARTS + 2);
    /* the longest run's starts by hand and by the app, each within its own
       bound (the reporter opens the app by hand only for the former) */
    CHECK(worstHand <= ICO_D179_RESTARTS && worstSelf <= ICO_D179_SELF_RESTARTS &&
              worst == 1 + worstHand + worstSelf,
          "the longest run: %d starts = 1 + %d by hand + %d by the app", worst, worstHand,
          worstSelf);
    printf("the run's bound: %d runs modelled (%d executions clean), the most starts %d (1 + %d "
           "by hand + %d by the app; %s)\n",
           runs, clean, worst, worstHand, worstSelf, worstWhat);
    /* every execution lost and survived: the app's own starts run out, the
       starts by hand follow, and the first answers are still reached */
    {
        static IcoD179Progress e;
        memset(ev, EV_SELF, sizeof(ev));
        int ex = 0;
        const int ne = simRun(ev, &ex, why, sizeof(why));
        CHECK(ne > 0 && ico_d179_parse(&e, s_sim, BUILD) == 0, "every execution lost: %s",
              ne < 0 ? why : "");
        CHECK(simReserved(&e, "every execution lost and survived"),
              "every execution lost: the first answers reached");
        CHECK(e.handStarts <= ICO_D179_RESTARTS && e.selfStarts <= ICO_D179_SELF_RESTARTS,
              "every execution lost: %d by hand, %d by the app", e.handStarts, e.selfStarts);
    }
    /* a phone that loses the device at every risky step (every run of
       one) and survives it: every part completes on the app's own starts,
       nothing "not reached" */
    static IcoD179Progress q;
    memset(ev, EV_OK, sizeof(ev));
    s_simRisky = EV_SELF;
    int execs = 0;
    int n = simRun(ev, &execs, why, sizeof(why));
    CHECK(n > 0, "every risky step lost, survived: %s", n < 0 ? why : "");
    CHECK(ico_d179_parse(&q, s_sim, BUILD) == 0, "read back");
    int notReached = 0;
    for (int i = 0; i < q.nSteps; i++) {
        notReached += q.state[i] == ICO_D179_SKIPPED;
    }
    CHECK(notReached == 0 && q.selfStarts <= ICO_D179_SELF_RESTARTS && q.handStarts == 0,
          "every part completed on the app's own starts (%d skipped; %d self, %d hand starts)",
          notReached, q.selfStarts, q.handStarts);
    printf("the run's bound: every risky step lost and survived: %d starts, %d by the app\n", n,
           q.selfStarts);
    /* the same, the process dying each time (the starts by hand alone):
       G1's base, G4's reproduction and G3's first sub-steps answer before
       the rest, and what was not reached says why */
    s_simRisky = EV_LOSS;
    n = simRun(ev, &execs, why, sizeof(why));
    CHECK(n > 0, "every risky step lost, by hand: %s", n < 0 ? why : "");
    CHECK(ico_d179_parse(&q, s_sim, BUILD) == 0, "read back");
    static const char *const first[] = {"base_self", "g4_start", "g3_start"};
    for (int k = 0; k < 3; k++) {
        const int i = idx(first[k]);
        CHECK(q.state[i] == ICO_D179_DONE || q.state[i] == ICO_D179_LOST,
              "by hand: %s answered (%d: %s)", first[k], q.state[i], q.note[i]);
    }
    CHECK(simReserved(&q, "every risky step lost, by hand"), "by hand: the first answers");
    CHECK(q.state[idx("c_none")] != ICO_D179_SKIPPED, "by hand: c_none not cut by the cap (%s)",
          q.note[idx("c_none")]);
    for (int i = 0; i < q.nSteps; i++) {
        if (q.state[i] == ICO_D179_SKIPPED) {
            CHECK(strstr(q.note[i], "not reached") != NULL || strstr(q.note[i], "opened again"),
                  "by hand: %s skipped without its reason (%s)", ico_d179_steps(NULL)[i].id,
                  q.note[i]);
        }
    }
    /* the worst case of the app's own starts: the parts' starts clean (a
       lost start closes its part's risky steps), every other risky run
       lost and survived, the bisection to its deepest */
    s_simRisky = EV_SELF;
    s_simDeep = 1;
    n = simRun(ev, &execs, why, sizeof(why));
    CHECK(n > 0, "the deepest losses, survived: %s", n < 0 ? why : "");
    CHECK(ico_d179_parse(&q, s_sim, BUILD) == 0, "read back");
    notReached = 0;
    for (int i = 0; i < q.nSteps; i++) {
        notReached += q.state[i] == ICO_D179_SKIPPED;
    }
    CHECK(notReached == 0 && q.selfStarts <= ICO_D179_SELF_RESTARTS &&
              q.state[idx("c_half6")] == ICO_D179_LOST,
          "the deepest: every part completed (%d skipped; %d of at most %d starts by the app; "
          "c_half6 %d)",
          notReached, q.selfStarts, ICO_D179_SELF_RESTARTS, q.state[idx("c_half6")]);
    printf("the run's bound: the deepest losses survived: %d starts by the app (at most %d)\n",
           q.selfStarts, ICO_D179_SELF_RESTARTS);
    s_simRisky = 0;
    s_simDeep = 0;
}

/* the why's reserve: in the first screen's estimate, out of the frame
   budgets, spent by the why's time, kept across starts */
static void testWhyReserve(void)
{
    IcoD179Progress *p = calloc(1, sizeof(*p));
    ico_d179_new(p, BUILD);
    const double e0 = ico_d179_estimate_ms(p, 3, 0.0, 1);
    CHECK(ico_d179_why_left_ms(p) == ICO_D179_WHY_RESERVE_MS, "the whole reserve at first");
    p->usedMs = ICO_D179_BOUND_MS - ICO_D179_WHY_RESERVE_MS - 1000.0;
    CHECK(ico_d179_frame_budget(p, ICO_D179_G1, 3, 0.0) == ICO_D179_FRAME_LEAST_MS,
          "the reserve is not the frames' (%.0f)", ico_d179_frame_budget(p, ICO_D179_G1, 3, 0.0));
    p->usedMs = 0.0;
    p->whyMs = 50000.0;
    const double e1 = ico_d179_estimate_ms(p, 3, 0.0, 1);
    CHECK(e1 < e0, "the estimate counts the reserve left (%.0f then %.0f)", e0, e1);
    p->whyMs = ICO_D179_WHY_RESERVE_MS + 5000.0;
    CHECK(ico_d179_why_left_ms(p) == 0.0, "a spent reserve is 0");
    static char text[CAP];
    p->whyMs = 61234.0;
    (void)ico_d179_write(p, text, sizeof(text));
    IcoD179Progress *q = calloc(1, sizeof(*q));
    CHECK(ico_d179_parse(q, text, BUILD) == 0 && fabs(q->whyMs - 61234.0) < 1.0,
          "the why's time back (%.0f)", q->whyMs);
    free(q);
    free(p);
}

/* ------------------------------------------------ the director's bound

   The window's pump modelled with the director (ico_d179_dir_tick) over
   every start of the run, under games that show what they like: one that
   holds the title menu, one stuck in play, one stuck on a screen not known
   at the title, one that flickers on and off a still screen, one that
   jumps at random (stages outside the opening too), one in the background
   half the time, and one that answers the presses as the game does.  Each
   start must reach its part's end within the bound the director's own
   time-outs give, and the run must end (finished) within the cap's starts */
enum {
    G_MENU,
    G_PLAY,
    G_UNKNOWN,
    G_FLICKER,
    G_RANDOM,
    G_BG,
    G_REAL,     /* answers the presses, the cursor on New Game, no fade */
    G_CONTINUE, /* saves on the card: the cursor on Continue at each entry, a 1.5 s fade and
                   a card check that take no press, Continue's card check and file list */
    G_NOSAVES,  /* the New-Game-only menu (layout 13) after its fade */
    G_IGNORE,   /* the cursor on Continue, the first 5 presses on the menu dropped */
    G_OPENING,  /* the title's opening never ends (START dropped): the fallback's */
    G_NOKEEP,   /* the opening never ends and its picture is never kept (no press) */
    G_LOSSWAIT, /* the answering game, the device lost during a wait in the first start */
    G_MENUFAIL, /* the cursor never moves off Continue: the menu fails, the fallback's start at
                   the ride in keeps the opening's frames */
    G_KINDS
};

typedef struct Game {
    int kind;
    unsigned seed;
    int stage, layout, bg;
    double nextMs, readyAt;
    int real; /* the answering game's place (below) */
    int item, ignore;
} Game;

static unsigned lcg(unsigned *s)
{
    *s = *s * 1103515245u + 12345u;
    return *s >> 16;
}

static const int k_open[ICO_D179_PICK_STAGES] = {1, 41, 42, 43, 45, 40, 3};

/* the answering games' places: 0 boot sign, 1 the title's opening, 2 the
   menu, 3 the New Game screen, 4..9 the opening's stages 41..40, 10 the
   first room in play, 11 paused there, 20 Continue's card check, 21 its
   file list */
static void realMenu(Game *g, double t)
{
    g->real = 2;
    g->readyAt = t + (g->kind == G_REAL || g->kind == G_IGNORE ? 0.0 : 1500.0);
    g->item = g->kind == G_REAL ? 50 : 49; /* the cursor reset at each entry */
}

static void realStep(Game *g, double t, int pressed)
{
    switch (g->real) {
    case 0:
        if (pressed) {
            g->real = 1;
        }
        break;
    case 1:
        if (pressed == ICO_D179_PAD_START && g->kind != G_OPENING && g->kind != G_NOKEEP) {
            realMenu(g, t);
        }
        break;
    case 2:
        if (!pressed || t < g->readyAt) {
            break; /* the fade and the card check take no press */
        }
        if (g->ignore > 0) {
            g->ignore--;
            break;
        }
        if (g->kind == G_NOSAVES) {
            if (pressed == 0x0040) {
                g->real = 3;
            }
        } else if (g->kind == G_MENUFAIL && pressed != 0x0040) {
            /* the moves do nothing */
        } else if (pressed == ICO_D179_PAD_DOWN) {
            g->item = 50;
        } else if (pressed == ICO_D179_PAD_UP) {
            g->item = 49;
        } else if (pressed == 0x0040) {
            if (g->item == 50) {
                g->real = 3;
            } else {
                g->real = 20;
                g->nextMs = t + 1000.0;
            }
        }
        break;
    case 20:
        if (t >= g->nextMs) {
            g->real = 21;
        }
        break;
    case 21:
        if (pressed == 0x0010) {
            realMenu(g, t);
        }
        break;
    case 3:
        if (pressed == ICO_D179_PAD_START) {
            g->real = 4;
            g->nextMs = t + 20000.0;
        }
        break;
    case 10:
        if (pressed == ICO_D179_PAD_START) {
            g->real = 11;
        }
        break;
    case 11:
        if (pressed == ICO_D179_PAD_START) {
            g->real = 10;
        }
        break;
    default:
        /* the opening's stages: on by themselves, START skips a scene */
        if (g->real >= 4 && g->real < 10 && (t >= g->nextMs || pressed == ICO_D179_PAD_START)) {
            g->real++;
            g->nextMs = t + 20000.0;
        }
        break;
    }
    switch (g->real) {
    case 0:
        g->stage = 1;
        g->layout = 2;
        break;
    case 1:
        g->stage = 1;
        g->layout = 55;
        break;
    case 2:
        g->stage = 1;
        g->layout = g->kind == G_NOSAVES ? 13 : 12;
        break;
    case 3:
        g->stage = 1;
        g->layout = 80;
        break;
    case 20:
    case 21:
        g->stage = 1;
        g->layout = g->real == 20 ? 20 : 19;
        break;
    case 10:
    case 11:
        g->stage = 3;
        g->layout = g->real == 11 ? 57 : 54;
        break;
    default:
        g->stage = k_open[g->real - 3];
        g->layout = 54;
        break;
    }
}

static void gameShow(Game *g, double t, int pressed)
{
    switch (g->kind) {
    case G_MENU:
        g->stage = 1;
        g->layout = 12;
        break;
    case G_PLAY:
        g->stage = 42;
        g->layout = 54;
        break;
    case G_UNKNOWN:
        g->stage = 1;
        g->layout = 77;
        break;
    case G_FLICKER:
        g->stage = 1;
        g->layout = fmod(t, 2500.0) < 2400.0 ? 12 : 77;
        break;
    case G_RANDOM:
    case G_BG:
        if (t >= g->nextMs) {
            static const int stages[] = {1, 1, 41, 42, 3, 3, 99};
            static const int layouts[] = {12, 13, 57, 55, 54, 19, 77, 9, 80, 66};
            g->stage = stages[lcg(&g->seed) % 7];
            g->layout = layouts[lcg(&g->seed) % 10];
            g->nextMs = t + 300.0 + (double)(lcg(&g->seed) % 3000);
            g->bg = g->kind == G_BG && (lcg(&g->seed) & 1u);
        }
        break;
    default:
        realStep(g, t, pressed);
        break;
    }
}

static void testDirector(void)
{
    IcoD179Layouts l;
    memset(&l, 0, sizeof(l));
    l.stageTitle = 1;
    l.layoutScene = 55;
    l.layoutTitleContinue = 12;
    l.layoutTitleNew = 13;
    l.layoutVibe = 9;
    l.layoutLoadFiles = 19;
    l.layoutMcFiles = 14;
    l.layoutLoad = 25;
    l.layoutQuit = 66;
    l.layoutPause = 57;
    l.layoutNewGame = 80;
    l.padConfirm = 0x0040;
    l.padBack = 0x0010;
    l.itemContinue = 49;
    l.itemNew = 50;
    int nLive = 0;
    int n = 0;
    const IcoD179Step *t = ico_d179_steps(&n);
    for (int i = 0; i < n; i++) {
        nLive += t[i].kind == ICO_D179_K_LIVE;
    }
    /* a start's bound from the director's own time-outs (a step's run is
       instant here): the keeping journey, the plays of the opening again,
       one wait's bound and the part's time away from a still screen, each
       live configuration (held longer at most for its verdict), each
       step's hold, and a minute's slack */
    const double bound = ICO_D179_JOURNEY_MOST_MS * (1 + ICO_D179_JOURNEY2_TRIES) +
                         ICO_D179_REST_MS + ICO_D179_REST_PART_MS +
                         nLive * (ICO_D179_LIVE_MS + ICO_D179_LIVE_SETTLE_MS +
                                  ICO_D179_LIVE_MORE_MS + ICO_D179_REST_MS) +
                         n * (ICO_D179_HOLD_MS + ICO_D179_STABLE_MS) + ICO_D179_PART_COOL_MS +
                         60000.0;
    static IcoD179Progress p;
    static IcoD179Dir d;
    for (int kind = 0; kind < G_KINDS; kind++) {
        for (unsigned seed = 1; seed <= (kind == G_RANDOM || kind == G_BG ? 6u : 1u); seed++) {
            s_sim[0] = '\0';
            Game g;
            memset(&g, 0, sizeof(g));
            g.kind = kind;
            g.seed = seed;
            int ended = 0, starts = 0, badStart = 0, reached41First = 0;
            unsigned keptMask = 0; /* the opening's slots 1..6 kept by keeping journeys */
            double worst = 0.0;
            const int most = ICO_D179_RESTARTS + ICO_D179_SELF_RESTARTS + 3;
            for (starts = 1; starts <= most && !ended && !badStart; starts++) {
                if (ico_d179_parse(&p, s_sim, BUILD) != 0) {
                    ico_d179_new(&p, BUILD);
                }
                IcoD179Start st;
                ico_d179_start(&p, &st);
                (void)ico_d179_write(&p, s_sim, sizeof(s_sim)); /* as the window's env */
                if (st.group < 0) {
                    ended = p.finished;
                    break;
                }
                if (st.ask || st.gate) {
                    /* the screens answered (go on, share) and the part
                       begun in this model's process */
                    if (st.ask) {
                        ico_d179_stopped_answer(&p, 1);
                    }
                    if (!ico_d179_gate_open(&p, st.group)) {
                        ico_d179_gate_mark(&p, ICO_D179_GATE_SHARED);
                    }
                    ico_d179_start_go(&p, &st);
                }
                ico_d179_dir_init(&d, st.group);
                IcoD179Obs o;
                memset(&o, 0, sizeof(o));
                o.lay = &l;
                o.thermal = -1;            /* not read (the hold rule's own test: testGentle) */
                o.load.playerUncapped = 1; /* every live configuration within the load rule */
                for (int i = 0; i < ICO_D179_PICK_STAGES; i++) {
                    o.opening[i] = k_open[i];
                }
                /* the frames as the run kept them: the title's at every boot
                   but G_NOKEEP's, the scenes as keeping journeys passed them */
                o.nFrames = 1;
                o.ready = kind == G_NOKEEP ? 0 : ICO_D179_J_TITLE_KEPT;
                if (kind >= G_REAL) {
                    /* each start boots again; the fallback's start enters at
                       the ride in (ICO_START_STAGE) */
                    memset(&g, 0, sizeof(g));
                    g.kind = kind;
                    g.ignore = kind == G_IGNORE ? 5 : 0;
                    /* the env's boot (ico_d179_group_env): the first room
                       once the scenes are kept (not G4), the ride in after
                       the menu failed */
                    g.real = keptMask == 0x7Eu && st.group != ICO_D179_G4 ? 10 : p.viaRide ? 4 : 0;
                    g.nextMs = 20000.0;
                }
                int pressed = 0, partEnd = 0, died = 0;
                double now = 0.0, goneAt = -1.0;
                uint32_t roomPics = 0;
                for (; now <= bound * 4.0 && !partEnd && !died; now += 200.0) {
                    gameShow(&g, now, pressed);
                    pressed = 0;
                    o.nowMs = now;
                    o.stage = g.stage;
                    o.layout = g.layout;
                    o.background = g.bg;
                    l.menuItem = kind >= G_REAL && (g.real == 2) ? g.item : -1;
                    l.inputReady = kind >= G_REAL ? (g.real == 2 ? now >= g.readyAt : 1) : -1;
                    if (starts == 1 && g.stage == 41) {
                        reached41First = 1;
                    }
                    if (d.mode == 1 && !d.play) {
                        for (int i = 1; i < ICO_D179_PICK_STAGES; i++) {
                            keptMask |= g.stage == k_open[i] ? 1u << i : 0u;
                        }
                    }
                    o.scenesKept = keptMask == 0x7Eu;
                    if (keptMask & (1u << 6)) {
                        o.ready |= ICO_D179_J_ROOM_KEPT;
                    }
                    if (g.stage == 3 && g.layout != 57) {
                        roomPics += 2;
                    }
                    o.roomPics = roomPics;
                    /* the device lost during a wait: the loss path ends the
                       process 5 s later */
                    if (kind == G_LOSSWAIT && starts == 1 && d.mode == 0 && now > 200000.0 &&
                        goneAt < 0.0) {
                        goneAt = now;
                    }
                    o.deviceGone = goneAt >= 0.0;
                    if (goneAt >= 0.0 && now - goneAt > 5000.0) {
                        died = 1;
                        break;
                    }
                    IcoD179Act a;
                    switch (ico_d179_dir_tick(&d, &p, &o, &a)) {
                    case ICO_D179_DO_PRESS:
                        pressed = a.word;
                        break;
                    case ICO_D179_DO_JOURNEY_BEGIN:
                        roomPics = 0;
                        break;
                    case ICO_D179_DO_START_END: {
                        const int s0 = ico_d179_group_start(st.group);
                        (void)ico_d179_end(&p, s0, ICO_D179_DONE, "started", 0.0, 0);
                        break;
                    }
                    case ICO_D179_DO_BENCH:
                        ico_d179_begin(&p, a.step, "the model");
                        if (ico_d179_steps(NULL)[a.step].kind == ICO_D179_K_CMP) {
                            p.takes[a.step] = 40u;
                        }
                        (void)ico_d179_end(&p, a.step, ICO_D179_DONE, "ran", 0.0, 0);
                        break;
                    case ICO_D179_DO_LIVE_END:
                        (void)ico_d179_end(&p, a.step, a.liveState, "held", 0.0, 0);
                        break;
                    case ICO_D179_DO_PART_END: {
                        char words[ICO_D179_NOTE];
                        const int next = ico_d179_part_end(&p, words, sizeof(words));
                        p.restartAsked = next >= 0 && ico_d179_may_restart(&p);
                        ico_d179_mark_ended(&p);
                        partEnd = 1;
                        break;
                    }
                    default:
                        break;
                    }
                }
                (void)ico_d179_write(&p, s_sim, sizeof(s_sim));
                /* the bound is on the app's time on the screen (the director's
                   clock: the background's time not counted) */
                worst = d.active > worst ? d.active : worst;
                if ((!partEnd && !died) || d.active > bound) {
                    CHECK(0, "game %d seed %u: start %d (part %d) did not end in %.0f s (%.0f s)",
                          kind, seed, starts, st.group, bound / 1000.0, d.active / 1000.0);
                    badStart = 1;
                }
                ended = p.finished;
            }
            if (!badStart) {
                CHECK(ended && p.ends == 1, "game %d seed %u: the run did not end (%d starts)",
                      kind, seed, starts);
            }
            if (kind >= G_REAL && kind != G_LOSSWAIT) {
                /* the answering games: the new game started (by the menu, or
                   by the fallback's start), the steps ran, none closed by a
                   bound */
                int bench = 0, live = 0, closed = 0;
                for (int i = 0; i < n; i++) {
                    bench += t[i].kind == ICO_D179_K_BENCH && p.state[i] == ICO_D179_DONE;
                    live += t[i].kind == ICO_D179_K_LIVE && p.state[i] == ICO_D179_DONE;
                    closed += strstr(p.note[i], "no still screen") != NULL ||
                              strstr(p.note[i], "first room was not reached") != NULL;
                }
                const int j0 = idx("journey");
                CHECK(keptMask == 0x7Eu, "game %d: the opening's frames 41..3 kept (%02x)", kind,
                      keptMask);
                CHECK(bench >= 20 && live == nLive && closed == 0 && p.state[j0] == ICO_D179_DONE,
                      "game %d: %d bench steps, %d of %d live, %d closed by a bound, the journey "
                      "%d (%s)",
                      kind, bench, live, nLive, closed, p.state[j0], p.note[j0]);
                if (kind == G_OPENING || kind == G_NOKEEP || kind == G_MENUFAIL) {
                    CHECK(p.viaRide == 1 && p.menuFails == 1,
                          "game %d: the fallback's start at the ride in (via %d, fails %d)", kind,
                          p.viaRide, p.menuFails);
                } else {
                    CHECK(p.viaRide == 0 && reached41First,
                          "game %d: the menu started the new game in the first start (via %d, "
                          "41 %d)",
                          kind, p.viaRide, reached41First);
                }
            }
            printf("the director: game %d seed %u: %d starts, the longest %.0f s (bound %.0f s)\n",
                   kind, seed, starts, worst / 1000.0, bound / 1000.0);
        }
    }
}

/* the sizing: the replays a step needs, the frames split, the modelled
   run times (the reporter's Mali-G52, a Pixel) printed */
static void setFrames(IcoD179Progress *p)
{
    static const int kinds[7] = {
        ICO_D179_KIND_OTHER + 0, ICO_D179_KIND_OTHER + 1, ICO_BENCH_BOAT, ICO_BENCH_HALL43,
        ICO_BENCH_HALL45,        ICO_D179_KIND_OTHER + 5, ICO_BENCH_ROOM3};
    p->nFrames = 7;
    for (int i = 0; i < 7; i++) {
        memset(&p->frame[i], 0, sizeof(p->frame[i]));
        p->frame[i].kind = kinds[i];
    }
}

static void testSizing(void)
{
    CHECK(ICO_D179_REPLAYS_TIMED(1) == 26 && ICO_D179_REPLAYS_TIMED(0) == 18 &&
              ICO_D179_REPLAYS_PIC == 14,
          "the replays: timed exact %d, timed priced %d, picture only %d",
          ICO_D179_REPLAYS_TIMED(1), ICO_D179_REPLAYS_TIMED(0), ICO_D179_REPLAYS_PIC);
    int kinds[7] = {ICO_D179_KIND_OTHER + 0, ICO_D179_KIND_OTHER + 1, ICO_BENCH_BOAT,
                    ICO_BENCH_HALL43,        ICO_BENCH_HALL45,        ICO_D179_KIND_OTHER + 5,
                    ICO_BENCH_ROOM3};
    int t[7], pc[7], nt = 0, np = 0;
    ico_d179_split_frames(kinds, 7, 1, t, &nt, pc, &np);
    CHECK(nt == 3 && t[0] == 2 && t[1] == 3 && t[2] == 6 && np == 4, "exact: %d timed, %d pictures",
          nt, np);
    ico_d179_split_frames(kinds, 7, 0, t, &nt, pc, &np);
    CHECK(nt == 3 && np == 0, "priced: the three timed alone (%d, %d)", nt, np);
    ico_d179_split_frames(kinds, 2, 1, t, &nt, pc, &np);
    CHECK(nt == 2 && np == 0, "no timed kind: the first ones timed (%d, %d)", nt, np);
    static const double pixel[7] = {8.0, 8.0, 8.0, 8.0, 8.0, 8.0, 8.0};
    static IcoD179Progress p, q;
    ico_d179_new(&p, BUILD);
    setFrames(&p);
    /* the frames kept (the opening's journey done) */
    p.state[0] = ICO_D179_DONE;
    const double exactBoat = ico_d179_step_ms(&p, idx("occlusion"), ico_d179_mali_pic_ms);
    /* each frame's replays and the idle gap after them as long (the GPU
       busy half the time) */
    /* (the timed frames with the share of second rounds the estimate takes) */
    CHECK(fabs(exactBoat - (ICO_D179_STEP_OVERHEAD_MS +
                            2.0 * (3.0 * ICO_D179_WARM_LEAST_MS + 26.0 * (88 + 36 + 37)) +
                            ICO_D179_AGAIN_SHARE * 2.0 *
                                (3.0 * ICO_D179_WARM_LEAST_MS + 18.0 * (88 + 36 + 37)) +
                            2.0 * 14.0 * (36 + 28 + 34 + 41))) < 1.0,
          "an exact step on the Mali, its gaps in: %.0f ms", exactBoat);
    CHECK(ico_d179_step_ms(&p, idx("lamps_full"), ico_d179_mali_pic_ms) == 0.0,
          "a step above the game's own load is not run: no time");
    ico_d179_new(&q, BUILD);
    setFrames(&q); /* the run from the first start's journey on */
    const double warm =
        30000.0; /* a start warm from the run's own cache (assumed; measured on the phone) */
    const double mali = ico_d179_model_ms(&q, ico_d179_mali_pic_ms, warm);
    const double maliCold = ico_d179_model_ms(&q, ico_d179_mali_pic_ms, ICO_D179_PREPARE_MS);
    const double px = ico_d179_model_ms(&q, pixel, warm);
    /* a loss at every risky step, survived: each loss one more start (its
       boot and preparation) and the step again (the run model's count) */
    static IcoD179Progress r;
    static uint8_t ev[SIM_EXECS];
    char why[160];
    memset(ev, EV_OK, sizeof(ev));
    s_simRisky = EV_SELF;
    int execs = 0;
    const int n = simRun(ev, &execs, why, sizeof(why));
    s_simRisky = 0;
    CHECK(n > 0 && ico_d179_parse(&r, s_sim, BUILD) == 0, "the lossy run: %s", n < 0 ? why : "");
    int parts = 0;
    (void)ico_d179_part_of(0, &parts);
    const int partEnds = parts - 1;
    const int lossStarts = (r.selfStarts + r.handStarts) - partEnds;
    double rerun = 0.0;
    for (int i = 0; i < r.nSteps; i++) {
        if (r.state[i] == ICO_D179_LOST) {
            rerun += ico_d179_step_ms(&q, i, ico_d179_mali_pic_ms);
        }
    }
    const double lossy = mali + lossStarts * (ICO_D179_BOOT_MS + warm) + rerun;
    printf("the sizing: modelled run times: the Mali-G52 clean %.1f min (cold preparation %.1f), "
           "the Mali-G52 with a loss at every risky step %.1f min (%d more starts), a Pixel clean "
           "%.1f min\n",
           mali / 60000.0, maliCold / 60000.0, lossy / 60000.0, lossStarts, px / 60000.0);
    /* round 12's 12.9 minutes clean on the Mali, with the gentle rules'
       gaps (the GPU busy at most half the measuring), the cool-offs between
       parts, the narrow scopes' part, the lean pre-pass part (stage 1) and
       two interleaved rounds after a time-based warm-up a timed frame:
       about 23 minutes */
    CHECK(mali < 25.0 * 60000.0 && px < mali && lossy > mali, "the modelled times (%.0f %.0f %.0f)",
          mali, px, lossy);
}

/* the live phase's second round: only where the first's halves disagree */
static void testLiveSecond(void)
{
    static IcoD179Progress p;
    ico_d179_new(&p, BUILD);
    const int a = idx("live_orig_one"), b = idx("live_orig_one_b");
    CHECK(ico_d179_live_second(&p, a) == 1 && ico_d179_live_second(&p, b) == 1,
          "no first round's numbers: the second runs");
    IcoD179LiveRes r;
    memset(&r, 0, sizeof(r));
    r.step = (uint8_t)a;
    ico_d179_live_keep(&p, &r);
    CHECK(ico_d179_live_second(&p, b) == 0, "halves agreed: no second round");
    r.drift = 1;
    ico_d179_live_keep(&p, &r);
    CHECK(ico_d179_live_second(&p, b) == 1, "halves disagree: the second round");
    /* the drift check itself: a steady 40 ms, then 80 ms */
    IcoD179Live l;
    ico_d179_live_reset(&l);
    double t = 0.0;
    for (int i = 0; i < 61; i++) {
        t += i < 31 ? 40.0 : 80.0;
        ico_d179_live_add(&l, 1, t, 1, 20.0, 0, 0, 0, 0, 0);
    }
    IcoD179LiveRes d;
    memset(&d, 0, sizeof(d));
    ico_d179_live_finish(&l, &d);
    CHECK(d.drift == 1, "a rate that halved: drift");
    ico_d179_live_reset(&l);
    t = 0.0;
    for (int i = 0; i < 61; i++) {
        t += 40.0;
        ico_d179_live_add(&l, 1, t, 1, 20.0, 0, 0, 0, 0, 0);
    }
    ico_d179_live_finish(&l, &d);
    CHECK(d.drift == 0, "a steady rate: no drift");
}

/* the owner's dry run (ICO_DIAG179_DRYLOSS): its two steps first in stage
   2 (a part of their own on the safe settings), risky, never run again after
   their loss, under their own results heading; none of them in the
   reporter's build, and no deliberate GPU hang in any */
static void testDry(void)
{
#if ICO_DIAG179_DRYLOSS
    static const char *const ids[2] = {"dry_fake_loss", "dry_kill"};
    static IcoD179Progress p;
    static char text[CAP];
    ico_d179_new(&p, BUILD);
    for (int k = 0; k < 2; k++) {
        const int i = idx(ids[k]);
        CHECK(ico_d179_steps(NULL)[i].group == ICO_D179_GDRY && ico_d179_steps(NULL)[i].risky &&
                  i < idx("g4_start") && ico_d179_stage(ICO_D179_GDRY) == 2,
              "%s: its own part, risky, first in stage 2", ids[k]);
        CHECK(ico_d179_end(&p, i, ICO_D179_LOST, "lost the device on picture 1 of 1", 0.0, 0) ==
                      ICO_D179_LOST &&
                  !p.armed[i] && strstr(p.note[i], "subject itself") == NULL,
              "%s: lost once, never run again (%s)", ids[k], p.note[i]);
    }
    (void)ico_d179_summary(&p, text, sizeof(text));
    CHECK(strstr(text, "(dry run) the loss recovery:\n  dry run: dry_fake_loss: lost the device: "
                       "lost the device on picture 1 of 1") != NULL,
          "the dry run's lines");
#else
    CHECK(ico_d179_step_index("dry_fake_loss") < 0 && ico_d179_step_index("dry_kill") < 0,
          "no dry run in the reporter's build");
    CHECK(ico_d179_part_of(ICO_D179_GDRY, NULL) == 0, "no dry part in the reporter's build");
#endif
    CHECK(ico_d179_step_index("dry_real_loss") < 0, "no deliberate GPU hang in any build");
}

/* the boot before the first stage loads (stage_no -1) does not end the
   journey as a stage outside the opening */
static void testBootStage(void)
{
    IcoD179Layouts l;
    memset(&l, 0, sizeof(l));
    l.stageTitle = 1;
    l.layoutScene = 55;
    l.layoutTitleContinue = 12;
    l.layoutTitleNew = 13;
    l.layoutPause = 57;
    l.layoutNewGame = -1;
    l.layoutQuit = -1;
    l.menuItem = l.inputReady = -1;
    static IcoD179Progress p;
    static IcoD179Dir d;
    ico_d179_new(&p, BUILD);
    IcoD179Start st;
    ico_d179_start(&p, &st);
    ico_d179_dir_init(&d, st.group);
    IcoD179Obs o;
    memset(&o, 0, sizeof(o));
    o.lay = &l;
    static const int open7[ICO_D179_PICK_STAGES] = {1, 41, 42, 43, 45, 40, 3};
    memcpy(o.opening, open7, sizeof(open7));
    IcoD179Act a;
    int ended = 0, began = 0;
    for (double t = 0.0; t < 20000.0; t += 200.0) {
        o.nowMs = t;
        o.stage = -1;
        o.layout = -1;
        const int k = ico_d179_dir_tick(&d, &p, &o, &a);
        began |= k == ICO_D179_DO_JOURNEY_BEGIN;
        ended |= k == ICO_D179_DO_JOURNEY_END;
    }
    CHECK(began && !ended && d.mode == 1, "the boot's stage -1: the journey goes on (%d %d)", began,
          ended);
}

/* ------------------------------------------------ round 15: the gentle run

   The GPU's busy share while measuring at most ICO_D179_DUTY (the idle gap
   after each kept picture's replays), the memory rule's arithmetic, the
   heat hold and its bound, the load rule, and every step's worst case
   inside the app */
static void testGentle(void)
{
    /* the duty share: busy / (busy + gap) at most a half for every frame
       the run makes (a frame's replays take well under the gap's cap) */
    static const double busy[] = {50.0, 1000.0, 4186.0, 12000.0, ICO_D179_GAP_MOST_MS};
    for (size_t i = 0; i < sizeof(busy) / sizeof(busy[0]); i++) {
        const double g = ico_d179_gap_ms(busy[i]);
        const double share = busy[i] / (busy[i] + g);
        CHECK(share <= ICO_D179_DUTY + 1e-9, "busy %.0f ms: a %.0f ms gap, the share %.3f", busy[i],
              g, share);
    }
    CHECK(ICO_D179_DUTY <= 0.5, "the GPU busy at most half the measuring (%.2f)", ICO_D179_DUTY);
    CHECK(ico_d179_gap_ms(0.0) == 0.0, "nothing run: no gap");
    /* a second round only where the first is not decisive, and the two as
       one result */
    {
        IcoD179Res a, b, m;
        memset(&a, 0, sizeof(a));
        a.baseMs = 40.0f;
        a.varMs = 36.0f;
        a.lo = -4.5f;
        a.hi = -3.5f;
        a.spread = 1.0f;
        CHECK(ico_d179_res_decisive(&a), "4 ms against a 1 ms spread: decisive, one round");
        a.varMs = 38.5f;
        a.lo = -1.8f;
        a.hi = -1.2f;
        CHECK(!ico_d179_res_decisive(&a), "1.5 ms against a 1 ms spread: a second round");
        /* by the GPU's time where its stamps are valid (the owner's crack_off
           on the boat: the picture -0.29 ms within its 1.12 spread, the GPU
           12.15 against 12.89 with quartile ranges near 0.1) */
        IcoD179Res g;
        memset(&g, 0, sizeof(g));
        g.baseMs = 12.98f;
        g.varMs = 12.69f;
        g.lo = -0.29f;
        g.hi = -0.29f;
        g.spread = 1.12f;
        g.gpuBase = 12.89f;
        g.gpuVar = 12.15f;
        double gsp = 0.0, ge = 0.0;
        CHECK(!ico_d179_res_by_gpu(&g) && !ico_d179_resolved(&g, &gsp, &ge),
              "no GPU spread read: by the picture, not resolved");
        g.gpuSpread = 0.10f;
        CHECK(ico_d179_res_by_gpu(&g) && ico_d179_resolved(&g, &gsp, &ge) &&
                  fabs(ge + 0.74) < 0.01 && fabs(gsp - 0.10) < 0.01 && ico_d179_res_decisive(&g),
              "the GPU's spread read: by the GPU's time, -0.74 against 0.10, decisive (%.2f %.2f)",
              ge, gsp);
        b = a;
        b.varMs = 38.7f;
        b.lo = -1.4f;
        b.hi = -1.0f;
        b.spread = 1.2f;
        b.compared = 4;
        a.compared = 4;
        ico_d179_res_merge(&a, &b, &m);
        CHECK(fabsf(m.varMs - 38.6f) < 0.01f && m.lo == -1.8f && m.hi == -1.0f &&
                  m.spread == 1.2f && m.compared == 8,
              "the two rounds as one (%.2f %.2f..%.2f %.2f %u)", (double)m.varMs, (double)m.lo,
              (double)m.hi, (double)m.spread, (unsigned)m.compared);
    }
    /* the memory rule: a kept frame (the reporter's 6.9 MB), its parse and
       copy (three times its bytes) and two readbacks at 2364x1080 within a
       quarter of MemAvailable */
    const uint64_t frame = 6875514u;
    const double need = 3.0 * (double)frame + 2.0 * 4.0 * 2364.0 * 1080.0;
    CHECK(ico_d179_frame_fits(frame, 2364, 1080, 615L * 1024L),
          "the reporter's lowest free memory (615 MB) holds one frame (%.1f MB)", need / 1048576.0);
    CHECK(!ico_d179_frame_fits(frame, 2364, 1080, (long)(need / 1024.0 / ICO_D179_MEM_SHARE) - 1),
          "just under the ceiling: left out");
    CHECK(ico_d179_frame_fits(frame, 2364, 1080, (long)(need / 1024.0 / ICO_D179_MEM_SHARE) + 1),
          "just over the ceiling: kept");
    CHECK(ico_d179_frame_fits(frame, 2364, 1080, 0), "not read: kept (one frame at a time)");
    CHECK(ICO_D179_MEM_SHARE <= 0.25, "the ceiling a quarter of the free memory at most");
    /* the heat hold: from moderate on, until light, bounded */
    int cooling = 0;
    CHECK(ico_d179_hold(0, &cooling, 500.0, 1000.0) && !cooling, "in the gap: hold");
    CHECK(!ico_d179_hold(0, &cooling, 1000.0, 1000.0), "the gap over: go");
    CHECK(ico_d179_hold(ICO_D179_THERMAL_PAUSE, &cooling, 5000.0, 1000.0) && cooling,
          "moderate: hold past the gap");
    CHECK(ico_d179_hold(ICO_D179_THERMAL_PAUSE, &cooling, 60000.0, 1000.0), "still moderate");
    CHECK(!ico_d179_hold(ICO_D179_THERMAL_PAUSE, &cooling, 1000.0 + ICO_D179_COOL_MOST_MS, 1000.0),
          "the bound: no longer");
    cooling = 1;
    CHECK(!ico_d179_hold(ICO_D179_THERMAL_RESUME, &cooling, 5000.0, 1000.0) && !cooling,
          "light again: go");
    cooling = 1;
    CHECK(!ico_d179_hold(-1, &cooling, 5000.0, 1000.0) && !cooling, "not read: no heat wait");
    /* the load rule */
    IcoD179Load l;
    memset(&l, 0, sizeof(l));
    l.origMs = 40.0;
    const char *why = NULL;
    CHECK(!ico_d179_step_load_ok(idx("lamps_full"), &l, &why) && why != NULL,
          "the lamps at full size: above the game's own");
    CHECK(!ico_d179_step_load_ok(idx("lamps_full"), NULL, NULL), "in the estimate too");
    CHECK(ico_d179_step_load_ok(idx("lamps_1x"), &l, NULL), "the lamps at one sample: less");
    CHECK(!ico_d179_step_load_ok(idx("live_free_one"), &l, &why),
          "as fast as it goes with time to spare at the player's rate: not run");
    l.baseMs = 41.0;
    CHECK(ico_d179_step_load_ok(idx("live_free_one"), &l, NULL),
          "the chip busy all the time at the game's rate: as fast as it goes adds none");
    l.baseMs = 0.0;
    l.playerUncapped = 1;
    CHECK(ico_d179_step_load_ok(idx("live_free_two"), &l, NULL), "the player's own setting");
    l.playerAt1x = 1;
    CHECK(!ico_d179_step_load_ok(idx("live_res"), &l, NULL),
          "the other size is the larger at 1x: not run");
    l.playerAt1x = 0;
    CHECK(ico_d179_step_load_ok(idx("live_res"), &l, NULL), "the other size the smaller: run");
    /* every step's worst case inside the app; none reaches outside it */
    int n = 0;
    const IcoD179Step *t = ico_d179_steps(&n);
    for (int i = 0; i < n; i++) {
        const char *w = ico_d179_step_worst(i);
        CHECK(!ico_d179_step_outside(i), "%s: its worst case reaches outside the app (%s)", t[i].id,
              w);
        if (t[i].risky || t[i].kind == ICO_D179_K_START) {
            CHECK(strncmp(w, "the app closes", 14) == 0, "%s: a risky step's worst case (%s)",
                  t[i].id, w);
        }
        /* stage 1 holds no step that can lose the device */
        CHECK(ico_d179_stage(t[i].group) == 2 || (!t[i].risky && t[i].kind != ICO_D179_K_START),
              "%s: a risky step in stage 1", t[i].id);
    }
}

/* the director's gentle holds: a gap after a step's replays, the heat
   pause (counted, bounded: the part's steps left closed), the cool-off
   before a part's end */
static void testGentleDirector(void)
{
    IcoD179Layouts l;
    memset(&l, 0, sizeof(l));
    l.stageTitle = 1;
    l.layoutScene = 55;
    l.layoutTitleContinue = 12;
    l.layoutTitleNew = 13;
    l.layoutPause = 57;
    l.layoutNewGame = -1;
    l.layoutQuit = -1;
    l.menuItem = l.inputReady = -1;
    static IcoD179Progress p;
    static IcoD179Dir d;
    ico_d179_new(&p, BUILD);
    p.state[idx("journey")] = ICO_D179_DONE;
    IcoD179Obs o;
    memset(&o, 0, sizeof(o));
    o.lay = &l;
    o.stage = 1;
    o.layout = 12; /* the title menu: a still screen */
    o.thermal = 0;
    o.load.playerUncapped = 1;
    static const int open7[ICO_D179_PICK_STAGES] = {1, 41, 42, 43, 45, 40, 3};
    memcpy(o.opening, open7, sizeof(open7));
    ico_d179_dir_init(&d, ICO_D179_G1);
    IcoD179Act a;
    double t = 0.0, benchAt = -1.0;
    int kind = 0;
    /* the first step on the still screen */
    for (; t < 10000.0 && kind != ICO_D179_DO_BENCH; t += 100.0) {
        o.nowMs = t;
        kind = ico_d179_dir_tick(&d, &p, &o, &a);
    }
    CHECK(kind == ICO_D179_DO_BENCH && p.thermalRead, "a bench step on the still screen (%d)",
          kind);
    const int s1 = a.step;
    ico_d179_begin(&p, s1, "x");
    (void)ico_d179_end(&p, s1, ICO_D179_DONE, "ran", 0.0, 0);
    ico_d179_dir_rested(&d, 3000.0); /* its last frame's replays: 3 s busy */
    const double restedAt = d.active;
    for (kind = 0; t < 30000.0 && kind != ICO_D179_DO_BENCH; t += 100.0) {
        o.nowMs = t;
        kind = ico_d179_dir_tick(&d, &p, &o, &a);
        if (kind == ICO_D179_DO_BENCH) {
            benchAt = d.active;
        }
    }
    CHECK(benchAt - restedAt >= ico_d179_gap_ms(3000.0) - 1.0,
          "the next step after the gap (%.0f ms after, the gap %.0f)", benchAt - restedAt,
          ico_d179_gap_ms(3000.0));
    /* warm: the screen says so, the pause counted, the step after it */
    ico_d179_begin(&p, a.step, "x");
    (void)ico_d179_end(&p, a.step, ICO_D179_DONE, "ran", 0.0, 0);
    o.thermal = 3;
    int cool = 0;
    for (kind = 0; t < 100000.0 && kind != ICO_D179_DO_BENCH; t += 100.0) {
        o.nowMs = t;
        o.thermal = t < 90000.0 ? 3 : 1;
        kind = ico_d179_dir_tick(&d, &p, &o, &a);
        cool |= a.screen == ICO_D179_SCR_COOL;
    }
    CHECK(cool && p.coolPauses == 1 && p.coolMs > 40000.0 && kind == ICO_D179_DO_BENCH,
          "the heat pause: on the screen, counted (%d, %.0f s), then the step", p.coolPauses,
          p.coolMs / 1000.0);
    ico_d179_begin(&p, a.step, "x");
    (void)ico_d179_end(&p, a.step, ICO_D179_DONE, "ran", 0.0, 0);
    /* warm past the bound: the part's steps left closed with the reason */
    o.thermal = 4;
    const double from = t;
    for (kind = 0; t < from + ICO_D179_COOL_MOST_MS + 20000.0 && kind != ICO_D179_DO_PART_END;
         t += 100.0) {
        o.nowMs = t;
        kind = ico_d179_dir_tick(&d, &p, &o, &a);
        CHECK(kind != ICO_D179_DO_BENCH && kind != ICO_D179_DO_LIVE_BEGIN &&
                  kind != ICO_D179_DO_JOURNEY_BEGIN,
              "nothing begins while the phone is warm");
    }
    const int left = ico_d179_next(&p, ICO_D179_G1);
    CHECK(kind == ICO_D179_DO_PART_END && left < 0 &&
              strstr(p.note[idx("cut_last")], "the phone stayed warm") != NULL,
          "warm past the bound: the part ends, its steps say why (%s)", p.note[idx("cut_last")]);
    /* a bench step in flight (H4-1): its frames one a pump, the gap and the
       heat hold as pumps that return at once (the game presents, input and
       the lifecycle are served, the watchdog is fed); warm past the bound:
       the frame call says stop, the part's other steps closed */
    ico_d179_new(&p, BUILD);
    p.state[idx("journey")] = ICO_D179_DONE;
    ico_d179_dir_init(&d, ICO_D179_G1);
    o.thermal = 0;
    const int bs = idx("passes");
    ico_d179_begin(&p, bs, "the replays");
    ico_d179_dir_bench_begun(&d, bs);
    t = 0.0;
    o.nowMs = t;
    CHECK(ico_d179_dir_tick(&d, &p, &o, &a) == ICO_D179_DO_BENCH_FRAME && a.step == bs &&
              a.word == 0,
          "the first frame at once");
    ico_d179_dir_rested(&d, 3000.0);
    int frames = 0, holds = 0;
    for (t = 100.0; t < 2900.0; t += 100.0) {
        o.nowMs = t;
        const int k = ico_d179_dir_tick(&d, &p, &o, &a);
        frames += k == ICO_D179_DO_BENCH_FRAME;
        holds += k == ICO_D179_DO_NONE && a.screen == ICO_D179_SCR_COOL;
    }
    CHECK(frames == 0 && holds > 20, "the gap: pumps that hold, no frame (%d frames, %d holds)",
          frames, holds);
    for (kind = 0; t < 5000.0 && kind != ICO_D179_DO_BENCH_FRAME; t += 100.0) {
        o.nowMs = t;
        kind = ico_d179_dir_tick(&d, &p, &o, &a);
    }
    CHECK(kind == ICO_D179_DO_BENCH_FRAME && a.word == 0, "the next frame after the gap");
    ico_d179_dir_rested(&d, 1000.0);
    o.thermal = 3;
    const double warmFrom = t;
    for (kind = 0;
         t < warmFrom + ICO_D179_COOL_MOST_MS + 20000.0 && kind != ICO_D179_DO_BENCH_FRAME;
         t += 100.0) {
        o.nowMs = t;
        kind = ico_d179_dir_tick(&d, &p, &o, &a);
    }
    CHECK(kind == ICO_D179_DO_BENCH_FRAME && a.word == 1 &&
              p.state[idx("occlusion")] == ICO_D179_NA && p.state[bs] == ICO_D179_RUNNING,
          "warm past the bound between frames: stop the step, the others closed (word %d)", a.word);
    ico_d179_dir_bench_over(&d);
    CHECK(d.mode == 0, "the steps again");
    /* the cool-off before a part's end */
    ico_d179_new(&p, BUILD);
    setAll(&p, ICO_D179_G1, ICO_D179_DONE);
    ico_d179_dir_init(&d, ICO_D179_G1);
    o.thermal = 0;
    int ended = 0;
    double endAt = 0.0;
    for (t = 0.0; t < 30000.0 && !ended; t += 100.0) {
        o.nowMs = t;
        ended = ico_d179_dir_tick(&d, &p, &o, &a) == ICO_D179_DO_PART_END;
        endAt = d.active;
    }
    CHECK(ended && endAt >= ICO_D179_PART_COOL_MS, "the part ends after its cool-off (%.0f ms)",
          endAt);
}

/* the phone's restart seen at the next start: the step in flight marked,
   its kind closed for the run; the stopped-unexpectedly screen asks at
   every start until answered and never goes on by itself */
static void testReboot(void)
{
    static IcoD179Progress p;
    ico_d179_new(&p, BUILD);
    CHECK(ico_d179_set_boot(&p, "1a2b3c4d") == 0, "the first boot: nothing to compare");
    CHECK(ico_d179_set_boot(&p, "1a2b3c4d") == 0, "the same boot");
    CHECK(ico_d179_set_boot(&p, "") == 0 && strcmp(p.boot, "1a2b3c4d") == 0,
          "not read: no restart seen, the boot kept");
    CHECK(ico_d179_set_boot(&p, "99887766") == 1 && strcmp(p.boot, "99887766") == 0,
          "a new boot id: the phone restarted");
    /* a run in G4's place: the start step in flight when the phone went down */
    static char text[CAP];
    ico_d179_new(&p, BUILD);
    IcoD179Start st;
    (void)ico_d179_set_boot(&p, "1a2b3c4d");
    ico_d179_start(&p, &st);
    CHECK(st.group == ICO_D179_G1 && !st.ask && !st.gate && p.startOpen, "the first start");
    const int ab = idx("ab_zero"), nd = idx("ab_nodiscard"), self2 = idx("base_self2");
    for (int i = 0; i < ab; i++) {
        if (ico_d179_steps(NULL)[i].group != ICO_D179_G2) {
            p.state[i] = ICO_D179_DONE;
        }
    }
    p.state[idx("g2_start")] = ICO_D179_DONE;
    p.state[self2] = ICO_D179_DONE;
    p.shared1 = ICO_D179_GATE_SHARED;
    ico_d179_begin(&p, ab, "the step's replays");
    (void)ico_d179_write(&p, text, sizeof(text));
    /* the phone restarts; the next start */
    CHECK(ico_d179_parse(&p, text, BUILD) == 0 && p.startOpen, "read back: the start open");
    CHECK(ico_d179_set_boot(&p, "deadbeef") == 1, "the restart seen");
    ico_d179_start(&p, &st);
    CHECK(st.unexpected && st.ask && st.crashed == ab && st.stopped == ab && st.env == -1,
          "the next start asks first, the safe settings (ask %d crashed %d stopped %d env %d)",
          st.ask, st.crashed, st.stopped, st.env);
    CHECK(p.state[ab] == ICO_D179_LOST &&
              strstr(p.note[ab], "the phone restarted (or was switched off)") != NULL,
          "the step in flight: the phone stopped in it (%s)", p.note[ab]);
    CHECK(p.state[nd] == ICO_D179_NA && strstr(p.note[nd], "ab_zero was in flight") != NULL,
          "its kind closed for the run (%s)", p.note[nd]);
    CHECK(p.state[self2] == ICO_D179_DONE, "a step of another kind untouched");
    CHECK(p.state[idx("g2b_start")] == ICO_D179_TODO, "another part untouched");
    /* not answered: the next start asks again, naming the same step */
    ico_d179_mark_ended(&p); /* the share screen's start ran nothing */
    (void)ico_d179_write(&p, text, sizeof(text));
    CHECK(ico_d179_parse(&p, text, BUILD) == 0, "read back");
    (void)ico_d179_set_boot(&p, "deadbeef");
    ico_d179_start(&p, &st);
    CHECK(st.ask && st.stopped == ab && !p.rebooted, "asked again, the same step (%d)", st.stopped);
    /* answered: go on; the part begins only now */
    ico_d179_stopped_answer(&p, 1);
    CHECK(!p.stoppedAsk, "answered");
    ico_d179_start_go(&p, &st);
    CHECK(st.env == st.group && !st.ask, "the part's own settings from here");
    /* a kill (the same boot): asked, nothing closed but the step itself */
    ico_d179_new(&p, BUILD);
    (void)ico_d179_set_boot(&p, "1a2b3c4d");
    ico_d179_start(&p, &st);
    const int pa = idx("passes"), oc = idx("occlusion");
    ico_d179_begin(&p, pa, "the replays");
    (void)ico_d179_write(&p, text, sizeof(text));
    CHECK(ico_d179_parse(&p, text, BUILD) == 0, "read back");
    CHECK(ico_d179_set_boot(&p, "1a2b3c4d") == 0, "no restart of the phone");
    ico_d179_start(&p, &st);
    CHECK(st.ask && st.crashed < 0 && st.stopped == pa && p.state[oc] == ICO_D179_TODO &&
              strstr(p.note[pa], "the app ended during it") != NULL,
          "a kill: asked, the step lost alone (%s)", p.note[pa]);
    /* stop: the rest not run */
    ico_d179_stopped_answer(&p, 2);
    CHECK(p.skipped && ico_d179_group_now(&p) < 0, "stopped: the run's end");
    /* an ended start: the next goes on unasked */
    ico_d179_new(&p, BUILD);
    ico_d179_start(&p, &st);
    ico_d179_mark_ended(&p);
    (void)ico_d179_write(&p, text, sizeof(text));
    CHECK(ico_d179_parse(&p, text, BUILD) == 0, "read back");
    (void)ico_d179_set_boot(&p, "77777777");
    ico_d179_start(&p, &st);
    CHECK(!st.ask && !st.unexpected && st.crashed < 0, "an ended start: no ask, even after a "
                                                       "restart of the phone between");
}

/* the stopped-unexpectedly screen's answer: one tap goes on, two stop,
   none in 30 s the share screen (never on by itself) */
static void testStopped(void)
{
    CHECK(ico_d179_stopped_choice(0, 0.0, 0.0) == 0, "shown: wait");
    CHECK(ico_d179_stopped_choice(0, 0.0, ICO_D179_STOPPED_MS - 1.0) == 0, "29 s: wait");
    CHECK(ico_d179_stopped_choice(0, 0.0, ICO_D179_STOPPED_MS) == 3, "30 s: the share screen");
    CHECK(ico_d179_stopped_choice(0, 0.0, 10.0 * ICO_D179_STOPPED_MS) == 3,
          "long after: still the share screen, never on");
    CHECK(ico_d179_stopped_choice(1, ICO_D179_TAP2_MS - 1.0, 5000.0) == 0,
          "one tap: wait for a second");
    CHECK(ico_d179_stopped_choice(1, ICO_D179_TAP2_MS, 5000.0) == 1, "one tap alone: go on");
    CHECK(ico_d179_stopped_choice(1, ICO_D179_TAP2_MS, 60000.0) == 1,
          "one tap on the share screen: go on");
    CHECK(ico_d179_stopped_choice(2, 100.0, 5000.0) == 2, "two taps: stop");
    CHECK(ICO_D179_STOPPED_MS == 30000.0, "the share screen after 30 s");
}

/* stage 2 begins only after stage 1's results are shared (or the player
   chose to go on without); the order of stage 2; results on the disc name
   the step about to run */
static void testGate(void)
{
    static IcoD179Progress p;
    static char text[CAP];
    ico_d179_new(&p, BUILD);
    IcoD179Start st;
    ico_d179_start(&p, &st);
    CHECK(st.group == ICO_D179_G1 && !st.gate && ico_d179_gate_open(&p, ICO_D179_G1),
          "stage 1 needs no share");
    setAll(&p, ICO_D179_G1, ICO_D179_DONE);
    setAll(&p, ICO_D179_G2L, ICO_D179_DONE);
    setAll(&p, ICO_D179_GDRY, ICO_D179_DONE); /* (the dry run's part: none in the reporter's) */
    ico_d179_mark_ended(&p);
    (void)ico_d179_write(&p, text, sizeof(text));
    CHECK(ico_d179_parse(&p, text, BUILD) == 0, "read back");
    ico_d179_start(&p, &st);
    int running = 0, n = 0;
    (void)ico_d179_steps(&n);
    for (int i = 0; i < n; i++) {
        running += p.state[i] == ICO_D179_RUNNING;
    }
    CHECK(st.gate && st.env == -1 && running == 0 && ico_d179_stage(st.group) == 2,
          "stage 2 next, not shared: the share screen, nothing begun (gate %d, env %d, %d "
          "running)",
          st.gate, st.env, running);
    {
        const char *kv[16][2];
        int k = ico_d179_group_env(&p, st.env, 0, "41", "3", kv, 16), cmp = 0, row = 0;
        for (int i = 0; i < k; i++) {
            cmp |= strcmp(kv[i][0], "ICO_D179_CMP_START") == 0 && kv[i][1] != NULL;
            row |= strcmp(kv[i][0], "ICO_LOSS_ROW") == 0 && kv[i][1] && strcmp(kv[i][1], "1") == 0;
        }
        CHECK(!cmp && row, "the share screen's start: the safe settings");
    }
    /* left there: the next start shows it again */
    ico_d179_mark_ended(&p);
    (void)ico_d179_write(&p, text, sizeof(text));
    CHECK(ico_d179_parse(&p, text, BUILD) == 0, "read back");
    ico_d179_start(&p, &st);
    CHECK(st.gate && !st.ask, "not shared yet: again the share screen");
    ico_d179_gate_mark(&p, ICO_D179_GATE_SHARED);
    ico_d179_start_go(&p, &st);
    const int g4 = idx("g4_start");
    CHECK(p.state[g4] == ICO_D179_RUNNING && st.env == st.group,
          "shared: stage 2 begins with G4's reproduction (%d)", p.state[g4]);
    (void)ico_d179_summary(&p, text, sizeof(text));
    CHECK(strstr(text, "began after stage 1's results were shared") != NULL &&
              strstr(text, "about to run g4_start (") != NULL,
          "the results: the stages and the step about to run");
    (void)ico_d179_end(&p, g4, ICO_D179_DONE, "started", 0.0, 0);
    (void)ico_d179_summary(&p, text, sizeof(text));
    CHECK(strstr(text, "about to run") == NULL, "nothing in flight: no such line");
    /* going on without sharing is an answer of its own */
    ico_d179_gate_mark(&p, ICO_D179_GATE_WITHOUT);
    (void)ico_d179_summary(&p, text, sizeof(text));
    CHECK(strstr(text, "began without stage 1's results shared") != NULL, "said so");
    (void)ico_d179_write(&p, text, sizeof(text));
    static IcoD179Progress q;
    CHECK(ico_d179_parse(&q, text, BUILD) == 0 && q.shared1 == ICO_D179_GATE_WITHOUT,
          "kept across starts");
    /* stage 2's order: by what each answers for its risk */
    static const char *const order[] = {"g4_start",      "g3_start",  "c_none",
                                        "c_one",         "c_aligned", "c_unaligned",
                                        "scopes_narrow", "g2_start",  "g2b_start"};
    for (int k = 1; k < 9; k++) {
        CHECK(idx(order[k - 1]) < idx(order[k]), "%s before %s", order[k - 1], order[k]);
    }
    CHECK(idx("live_res_b") < idx("g4_start") && idx("cut_last") < idx("g4_start"),
          "stage 1 whole before stage 2");
    /* the parts that share G1's settings start as G1 */
    static const char *const keys[] = {"ICO_LOSS_ROW", "ICO_RD_VU_COMPACT", "ICO_RD_VU_ZERO",
                                       "ICO_RD_ONEPASS", "ICO_D179_CMP_START"};
    for (int k = 0; k < 5; k++) {
        CHECK(strcmp(envOf(ICO_D179_G1R, keys[k]), envOf(ICO_D179_G1, keys[k])) == 0 &&
                  strcmp(envOf(ICO_D179_GDRY, keys[k]), envOf(ICO_D179_G1, keys[k])) == 0,
              "%s: the safe settings' (%s)", keys[k], envOf(ICO_D179_G1R, keys[k]));
    }
    /* the lean pre-pass part (stage 1): v0.11.7's form on the reporter's
       phone, no start-up test, no compaction, no one-pass blend */
    CHECK(ico_d179_stage(ICO_D179_G2L) == 1 &&
              strcmp(envOf(ICO_D179_G2L, "ICO_RD_VU_RECORD"), "compute") == 0 &&
              strcmp(envOf(ICO_D179_G2L, "ICO_LOSS_ROW"), "") == 0 &&
              strcmp(envOf(ICO_D179_G2L, "ICO_RD_VU_ZERO"), "0") == 0 &&
              strcmp(envOf(ICO_D179_G2L, "ICO_RD_VU_NODISCARD"), "0") == 0 &&
              strcmp(envOf(ICO_D179_G2L, "ICO_RD_VU_FASTPS"), "0") == 0 &&
              strcmp(envOf(ICO_D179_G2L, "ICO_RD_ONEPASS"), "0") == 0 &&
              strcmp(envOf(ICO_D179_G2L, "ICO_RD_VU_COMPACT"), "0") == 0 &&
              strcmp(envOf(ICO_D179_G2L, "ICO_D179_CMP_START"), "(unset)") == 0 &&
              ico_d179_group_start(ICO_D179_G2L) < 0,
          "the lean pre-pass part's settings");
    CHECK(ico_d179_steps(NULL)[idx("live_orig_one")].group == ICO_D179_G2L &&
              ico_d179_steps(NULL)[idx("live_res")].group == ICO_D179_G2L &&
              ico_d179_steps(NULL)[idx("base_lean")].group == ICO_D179_G2L,
          "the live phase and the pre-pass's baseline in stage 1");
    CHECK(strcmp(envOf(ICO_D179_G2L, "ICO_GPU_ROBUST"), "0") == 0 &&
              strcmp(envOf(ICO_D179_G1, "ICO_GPU_ROBUST"), "(absent)") == 0,
          "the lean pre-pass part with robust access off (the clean runs' form); the others as "
          "the device decides");
    CHECK(ico_d179_steps(NULL)[idx("live_base")].group == ICO_D179_G1 &&
              ico_d179_steps(NULL)[idx("live_base")].sw == ICO_D179_LIVE_ORIG_ONE &&
              idx("live_base") < idx("base_lean"),
          "one live configuration on the proven base, before the pre-pass part");
    /* the first screen's check: the build's own marker, never the game's
       picture */
    {
        static uint8_t px[64 * 32 * 4];
        const uint32_t W = 64, H = 32, m = ICO_D179_MARK;
        memset(px, 0, sizeof(px)); /* a black game picture */
        CHECK(!ico_d179_marker_seen(px, W, H), "a black picture, no marker: not seen");
        for (uint32_t y = 0; y < m; y++) {
            for (uint32_t x = 0; x < 2 * m; x++) {
                uint8_t *q = px + ((size_t)y * W + x) * 4u;
                q[0] = x < m ? 250 : 5;
                q[1] = x < m ? 3 : 251;
                q[2] = x < m ? 252 : 2;
                q[3] = 255;
            }
        }
        CHECK(ico_d179_marker_seen(px, W, H), "a black picture with the marker: seen");
        CHECK(!ico_d179_marker_seen(NULL, 0, 0), "nothing read: not seen");
        IcoD179Blank b;
        int v = 0;
        memset(&b, 0, sizeof(b));
        v = ico_d179_blank_step(&b, 1, px, W, H, 0.0);
        CHECK(v == ICO_D179_BLANK_SEEN,
              "the black game picture with the marker: the run goes on "
              "(%d)",
              v);
        memset(&b, 0, sizeof(b));
        for (int i = 0; i < ICO_D179_BLANK_READS; i++) {
            v = ico_d179_blank_step(&b, 0, NULL, 0, 0, i * 1000.0);
        }
        CHECK(v == ICO_D179_BLANK_UNCHECKED, "every read failed: not checked, the run goes on (%d)",
              v);
        static uint8_t game[64 * 32 * 4];
        for (size_t i = 0; i < sizeof(game); i++) {
            game[i] = (uint8_t)(i * 7u); /* a picture of the game's own, no marker */
        }
        memset(&b, 0, sizeof(b));
        for (int i = 0; i < ICO_D179_BLANK_READS; i++) {
            v = ico_d179_blank_step(&b, 1, game, W, H, i * 100.0);
        }
        CHECK(v == ICO_D179_BLANK_PENDING, "ten reads without it in one second: not yet (%d)", v);
        memset(&b, 0, sizeof(b));
        for (int i = 0; i < ICO_D179_BLANK_READS; i++) {
            v = ico_d179_blank_step(&b, 1, game, W, H, i * 1000.0);
        }
        CHECK(v == ICO_D179_BLANK_MISSING,
              "ten reads over nine seconds, the game's picture shown but no marker: missing (%d)",
              v);
        memset(&b, 0, sizeof(b));
        for (int i = 0; i < 4; i++) {
            v = ico_d179_blank_step(&b, 1, game, W, H, i * 1000.0);
        }
        v = ico_d179_blank_step(&b, 1, px, W, H, 4000.0);
        CHECK(v == ICO_D179_BLANK_SEEN, "the marker late (a boot's black): seen (%d)", v);
        memset(&b, 0, sizeof(b));
        for (int i = 0; i < ICO_D179_BLANK_READS - 1; i++) {
            v = ico_d179_blank_step(&b, i % 2, game, W, H, i * 1000.0);
        }
        v = ico_d179_blank_step(&b, 0, NULL, 0, 0, ICO_D179_BLANK_MOST_MS);
        CHECK(v == ICO_D179_BLANK_UNCHECKED, "reads failing, then the minute: not checked (%d)", v);
        CHECK(ICO_D179_WARN_MS == 30000.0, "the warning goes on by itself after 30 s");
    }
    /* the part numbers in the run's order */
    int parts = 0;
    CHECK(ico_d179_part_of(ICO_D179_G1, &parts) == 1 &&
              ico_d179_part_of(ICO_D179_G2B, NULL) == parts,
          "part 1 first, G2b last of %d", parts);
}

/* which ends ask at the next start: a part's normal end, the app's own
   restart and a reopen by hand after a part's end do not; a kill, a loss
   that took the process and a restart of the phone do (the window's and
   the host tool's end marks: ico_d179_mark_ended) */
static void testEnds(void)
{
    static IcoD179Progress p;
    static char text[CAP];
    IcoD179Start st;

    enum { END_PART, END_SELF, END_HAND, END_KILL, END_LOSS, END_REBOOT };

    for (int e = END_PART; e <= END_REBOOT; e++) {
        ico_d179_new(&p, BUILD);
        (void)ico_d179_set_boot(&p, "1a2b3c4d");
        ico_d179_start(&p, &st);
        const int a = idx("passes");
        ico_d179_begin(&p, a, "the replays");
        if (e == END_PART || e == END_SELF || e == END_HAND) {
            (void)ico_d179_end(&p, a, ICO_D179_DONE, "ran", 1.0, 1);
            char words[ICO_D179_NOTE];
            (void)ico_d179_ask_reopen(&p, 2, words, sizeof(words));
            p.restartAsked = e == END_SELF;
            ico_d179_mark_ended(&p); /* group_end, self_restart */
        }
        /* END_KILL, END_LOSS (the process died with the device), END_REBOOT:
           no end written */
        (void)ico_d179_write(&p, text, sizeof(text));
        CHECK(ico_d179_parse(&p, text, BUILD) == 0, "read back");
        (void)ico_d179_set_boot(&p, e == END_REBOOT ? "deadbeef" : "1a2b3c4d");
        ico_d179_start(&p, &st);
        const int asks = e == END_KILL || e == END_LOSS || e == END_REBOOT;
        CHECK(st.ask == asks && st.unexpected == asks && (st.crashed == a) == (e == END_REBOOT),
              "end %d: ask %d (want %d), crashed %d", e, st.ask, asks, st.crashed);
        if (asks) {
            CHECK(st.stopped == a, "end %d: the step named (%d)", e, st.stopped);
        }
    }
}

int main(void)
{
    testTable();
    testCover();
    testStartLost();
    testCmpTake();
    testBisect();
    testLive();
    testSummary();
    testRoundTrip();
    testLoss();
    testBackground();
    testCap();
    testBound();
    testSkip();
    testPick();
    testJourney();
    testG4();
    testCrumbRuns();
    testRunBound();
    testDirector();
    testWhyReserve();
    testSizing();
    testLiveSecond();
    testGentle();
    testGentleDirector();
    testReboot();
    testStopped();
    testGate();
    testEnds();
    testDry();
    testBootStage();
    if (fails) {
        printf("diag179_plan: %d failures\n", fails);
        return 1;
    }
    printf("diag179_plan: ok\n");
    return 0;
}
