/*
 * port/platform/test/bench_plan_test.c
 *
 * The rc bench's pure parts (bench_plan.h): the picks of the opening's
 * frames over made-up records, the schedule (the rounds' turned orders and
 * the baseline blocks between), K from a picture time, the type 7 quantiles,
 * a frame's results over made-up samples (the deltas against the bracketing
 * baselines, an excluded sample left out, the drift), the ranking, and the
 * lines and the CSV row word for word.  Every expectation is worked out
 * from the rules in bench_plan.h's head comment.  The new game's scenes'
 * picks (the boat's heavy picture, the halls' and the room's counts, an arm
 * moving on, a stage change dropping it) and the picture check's pure parts
 * (bench_pic.h: the hash, the box and count of two made-up pictures, the
 * rounds from a round's time, a variant's tally of an intermittent
 * difference, the check and verdict lines word for word); the live
 * picture check's (bench_live.h: the spacing, the in-flight words, the
 * verdict lines, the kept set over made-up runs of more pictures and stages
 * than places, with two mutations of its rule that must fail, the run's
 * order and the end line's stages; the flicker watch's pictures in it, its
 * verdict line, the end line's part and the let-go reason).  The paired
 * schedule (ABBA, its serials and bounds), its arithmetic over made-up
 * samples (each row's replay less its alternation's baseline replay at the
 * same place, an excluded place left out, the median and quartiles, the
 * alternations' range, the old delta on the same blocks), the check
 * counters and flags (a removing row slower with a pass and 16.7 MB more
 * flagged, a row straddling 0 inside the noise, a row that leaves nothing
 * out never contradicted), the paired head line, the variant line's end and
 * the CSV's new columns after the old 30; the host's choice of rows
 * (bench_rows.h: families, parts of names without case, the baseline always,
 * "all", the words, the refusals).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "bench_live.h"
#include "bench_pic.h"
#include "bench_plan.h"
#include "bench_rows.h"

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

static int near(double a, double b)
{
    return fabs(a - b) < 1e-9;
}

static void testPick(void)
{
    IcoBenchPick p;
    ico_bench_pick_init(&p);
    uint32_t f = 1;
    int got = -2;
    /* 60 lamps pictures arm nothing; the 61st (more than 60 in a row) arms
       the plain lamps kind */
    for (int i = 0; i < 60; i++) {
        got = ico_bench_pick_picture(&p, 1, ICO_BENCH_PLAN_LAMPS, 0, f++);
        CHECK(got == -1, "lamps picture %d armed %d", i + 1, got);
    }
    got = ico_bench_pick_picture(&p, 1, ICO_BENCH_PLAN_LAMPS, 0, f++);
    CHECK(got == ICO_BENCH_LAMPS_PLAIN && p.armedFrame == 61, "the 61st arms plain (%d, %u)", got,
          p.armedFrame);
    /* one with a volume while plain is armed: nothing (one at a time) */
    got = ico_bench_pick_picture(&p, 1, ICO_BENCH_PLAN_LAMPS, 1, f++);
    CHECK(got == -1 && p.armed == ICO_BENCH_LAMPS_PLAIN, "a volume while plain is armed (%d)", got);
    /* a later plain one moves the arm to its frame */
    got = ico_bench_pick_picture(&p, 1, ICO_BENCH_PLAN_LAMPS, 0, f++);
    CHECK(got == ICO_BENCH_LAMPS_PLAIN && p.armedFrame == 63, "moved to 63 (%d, %u)", got,
          p.armedFrame);
    ico_bench_pick_done(&p, 1);
    CHECK(p.armed == -1 && (p.used & (1u << ICO_BENCH_LAMPS_PLAIN)), "plain used");
    got = ico_bench_pick_picture(&p, 1, ICO_BENCH_PLAN_LAMPS, 1, f++);
    CHECK(got == ICO_BENCH_LAMPS_VOLUME && p.armedFrame == 64, "the volume kind (%d)", got);
    ico_bench_pick_done(&p, 0); /* refused: used all the same */
    got = ico_bench_pick_picture(&p, 1, ICO_BENCH_PLAN_LAMPS, 1, f++);
    CHECK(got == -1, "a used kind does not arm again (%d)", got);
    /* a picture with no plan of the same frame continues the run; of a new
       frame it ends it */
    const uint32_t run0 = p.run;
    got = ico_bench_pick_picture(&p, 1, ICO_BENCH_PLAN_NONE, 0, f - 1);
    CHECK(got == -1 && p.run == run0, "a later present of the tick (%u, %u)", p.run, run0);
    got = ico_bench_pick_picture(&p, 1, ICO_BENCH_PLAN_NONE, 0, f++);
    CHECK(p.run == 0, "a new frame without a plan ends the run (%u)", p.run);
    /* DARK: the 61st arms; outside the opening the arm is dropped */
    for (int i = 0; i < 60; i++) {
        got = ico_bench_pick_picture(&p, 1, ICO_BENCH_PLAN_DARK, 0, f++);
    }
    CHECK(got == -1, "60 dark pictures (%d)", got);
    got = ico_bench_pick_picture(&p, 1, ICO_BENCH_PLAN_DARK, 0, f++);
    CHECK(got == ICO_BENCH_DARK, "the 61st dark arms (%d)", got);
    got = ico_bench_pick_picture(&p, 0, ICO_BENCH_PLAN_DARK, 0, f++);
    CHECK(got == -1 && p.armed == -1 && p.run == 0, "outside the opening: dropped");
    /* WHOLE: the 21st arms the sun */
    for (int i = 0; i < 20; i++) {
        got = ico_bench_pick_picture(&p, 1, ICO_BENCH_PLAN_WHOLE, 1, f++);
    }
    CHECK(got == -1, "20 whole pictures (%d)", got);
    got = ico_bench_pick_picture(&p, 1, ICO_BENCH_PLAN_WHOLE, 1, f++);
    CHECK(got == ICO_BENCH_SUN, "the 21st whole arms the sun (%d)", got);
    CHECK(strcmp(ico_bench_kind_name(ICO_BENCH_PAUSE), "the paused picture") == 0, "kind name");
    CHECK(strcmp(ico_bench_plan_name(2), "lamps") == 0 && strcmp(ico_bench_plan_name(9), "?") == 0,
          "plan names");
}

static void testSchedule(void)
{
    IcoBenchBlock b[64];
    /* m 5, two rounds, a baseline after every 4: round 0 from 1, round 1
       turned by 5 / 2 = 2 places */
    static const uint8_t want[][2] = {{0, 0}, {1, 0}, {2, 0}, {3, 0}, {4, 0}, {0, 0},
                                      {5, 0}, {0, 0}, {0, 1}, {3, 1}, {4, 1}, {5, 1},
                                      {1, 1}, {0, 1}, {2, 1}, {0, 1}};
    const int n = ico_bench_schedule(6, 2, 4, b, 64);
    CHECK(n == 16, "16 blocks (%d)", n);
    for (int i = 0; i < n && i < 16; i++) {
        CHECK(b[i].variant == want[i][0] && b[i].round == want[i][1],
              "block %d: variant %u round %u, want %u %u", i, b[i].variant, b[i].round, want[i][0],
              want[i][1]);
    }
    CHECK(ico_bench_schedule(1, 2, 4, b, 64) == 2 && b[0].variant == 0 && b[1].round == 1,
          "the baseline alone: a block a round");
    CHECK(ico_bench_schedule(0, 2, 4, b, 64) == 0, "no variant");
    CHECK(ico_bench_schedule(6, ICO_BENCH_ROUNDS + 1, 4, b, 64) == 0, "too many rounds");
    CHECK(ico_bench_schedule(6, 2, 0, b, 64) == 0, "every 0");
    CHECK(ico_bench_schedule(6, 2, 4, b, 15) == 0, "no room");
    /* the window's: ICO_BENCH_VARIANTS variants, 3 rounds fit the block bound */
    static IcoBenchBlock big[ICO_BENCH_BLOCKS];
    CHECK(ico_bench_schedule(ICO_BENCH_VARIANTS, ICO_BENCH_ROUNDS, 4, big, ICO_BENCH_BLOCKS) > 0,
          "the largest schedule fits");
}

static void testK(void)
{
    CHECK(ico_bench_k(20.0, 72, 3, 22000.0, 5, 10) == 10, "20 ms: the most");
    CHECK(ico_bench_k(30.0, 72, 3, 22000.0, 5, 10) == 7, "30 ms: 10 - 3");
    CHECK(ico_bench_k(40.0, 72, 3, 22000.0, 5, 10) == 5, "40 ms: 7 - 3 kept to 5");
    CHECK(ico_bench_k(100.0, 72, 3, 22000.0, 5, 10) == 5, "100 ms: the least");
    CHECK(ico_bench_k(0.0, 72, 3, 22000.0, 5, 10) == 10, "no time: the most");
}

static void testQuantiles(void)
{
    const float v[4] = {4.0f, 1.0f, 3.0f, 2.0f};
    CHECK(near(ico_bench_quantile(v, 4, 0.5), 2.5), "median 2.5");
    CHECK(near(ico_bench_quantile(v, 4, 0.25), 1.75), "q1 1.75");
    CHECK(near(ico_bench_quantile(v, 4, 0.75), 3.25), "q3 3.25");
    const float one = 7.0f;
    const IcoBenchStat s = ico_bench_stat(&one, 1);
    CHECK(near(s.median, 7.0) && near(s.q1, 7.0) && near(s.q3, 7.0) && s.n == 1, "one value");
    CHECK(near(ico_bench_quantile(v, 0, 0.5), 0.0), "none: 0");
}

static void sample(IcoBenchRun *run, int b, float pic, int excluded)
{
    IcoBenchSample *s = &run->s[b][run->ns[b]++];
    memset(s, 0, sizeof(*s));
    s->pictureMs = pic;
    s->gpuMs = 17.0f;
    s->gpuValid = 1;
    s->waitMs = 6.0f;
    s->passes = 14;
    s->draws = 500;
    s->tris = 25000;
    s->plan = 2;
    s->noVolume = 1;
    s->emptyComposites = 3;
    s->crackFills = 1;
    s->excluded = (uint8_t)excluded;
    run->excluded += (uint32_t)excluded;
}

static void testResults(void)
{
    static IcoBenchRun run;
    memset(&run, 0, sizeof(run));
    run.frame = 2;
    run.frames = 4;
    run.kind = ICO_BENCH_LAMPS_PLAIN;
    run.number = 1234;
    run.w = 3;
    run.k = 10;
    run.rounds = 1;
    run.every = 4;
    run.nVariants = 3;
    snprintf(run.info[0].name, sizeof(run.info[0].name), "baseline");
    snprintf(run.info[1].name, sizeof(run.info[1].name), "without the fog");
    run.info[1].knock = 1;
    run.info[1].sum = 2;
    run.info[1].removed = 7;
    snprintf(run.info[2].name, sizeof(run.info[2].name), "without list 4");
    run.info[2].knock = 1;
    run.info[2].sum = 1;
    run.nBlocks = ico_bench_schedule(3, 1, 4, run.block, ICO_BENCH_BLOCKS);
    CHECK(run.nBlocks == 4 && run.block[1].variant == 1 && run.block[2].variant == 2 &&
              run.block[3].variant == 0,
          "B 1 2 B (%d)", run.nBlocks);
    sample(&run, 0, 20.0f, 0);
    sample(&run, 0, 20.0f, 0);
    sample(&run, 0, 21.0f, 0);
    sample(&run, 1, 18.0f, 0);
    sample(&run, 1, 99.0f, 1); /* a pipeline made in it: left out */
    sample(&run, 1, 18.0f, 0);
    sample(&run, 1, 18.0f, 0);
    for (int j = 0; j < 3; j++) {
        sample(&run, 2, 19.5f, 0);
        sample(&run, 3, 21.0f, 0);
    }
    IcoBenchResult res[3];
    IcoBenchDrift d;
    ico_bench_results(&run, res, &d);
    CHECK(near(res[1].delta, -2.5) && res[1].deltaRounds == 1, "fog: 18 - (20 + 21) / 2 (%f)",
          res[1].delta);
    CHECK(near(res[2].delta, -1.0), "list 4: 19.5 - 20.5 (%f)", res[2].delta);
    CHECK(near(res[0].pic.median, 21.0) && near(res[0].pic.q1, 20.25) && res[0].pic.n == 6,
          "the baseline over both blocks (%f %f %d)", res[0].pic.median, res[0].pic.q1,
          res[0].pic.n);
    CHECK(res[1].pic.n == 3 && near(res[1].pic.median, 18.0), "the excluded sample left out");
    CHECK(d.blocks == 2 && near(d.first, 20.0) && near(d.last, 21.0) && near(d.hi - d.lo, 1.0),
          "drift");
    CHECK(ico_bench_variants_ran(res, 3) == 3, "every variant ran");

    char line[2048];
    ico_bench_head_line(line, sizeof(line), &run, 1500, 9000, "mailbox", 1);
    CHECK(strcmp(line, "bench: frame 2 of 4: a lamps picture without a shadow volume (frame 1234, "
                       "1500 commands, 9000 KB): 3 variants, 1 round of 3 warm-up and 10 timed "
                       "replays each, a baseline after every 4; present mode mailbox; GPU stamps "
                       "yes") == 0,
          "head: %s", line);
    ico_bench_variant_line(line, sizeof(line), &run, 1, &res[1]);
    CHECK(strcmp(line, "bench: frame 2 | without the fog | 14 passes, 500 draws, 25000 triangles "
                       "| picture 18.00 ms (18.00-18.00, n 3) | GPU 17.00 ms (17.00-17.00) | wait "
                       "6.00 ms | -2.50 ms against the baselines (rounds -2.50 to -2.50) | removed "
                       "7 | cuts: plan lamps, no volume 1, composites skipped 3, volumes merged 0, "
                       "crack fills 1, SCENE presented 0 | against "
                       "its baselines: "
                       "passes +0, draws +0, loaded +0.0 MB, stored +0.0 MB, pass area +0.00 "
                       "Mpx") == 0,
          "variant: %s", line);
    ico_bench_variant_line(line, sizeof(line), &run, 0, &res[0]);
    CHECK(strstr(line, "| picture 21.00 ms (20.25-21.00, n 6) |") != NULL &&
              strstr(line, "| wait 6.00 ms | the baseline | removed 0 |") != NULL,
          "baseline: %s", line);
    ico_bench_drift_line(line, sizeof(line), &run, &d);
    CHECK(strcmp(line, "bench: frame 2: the baseline over 2 blocks: first 20.00 ms, last 21.00 "
                       "ms, from 20.00 to 21.00 ms (drift 1.00 ms)") == 0,
          "drift: %s", line);
    int order[3];
    const int n = ico_bench_rank(&run, res, order, 3);
    CHECK(n == 2 && order[0] == 1 && order[1] == 2, "rank: fog, then list 4");
    ico_bench_rank_line(line, sizeof(line), &run, res, order, n, 0, 6);
    CHECK(strcmp(line, "bench: frame 2: what removing each part saves (the picture 21.00 ms): "
                       "without the fog 2.50 ms, without list 4 1.00 ms") == 0,
          "rank: %s", line);
    ico_bench_sum_line(line, sizeof(line), &run, res);
    CHECK(strncmp(line,
                  "bench: frame 2: the lists' savings add up to 1.00 ms of the picture's 21.00 "
                  "ms (5 %), the parts' (",
                  strlen("bench: frame 2: the lists' savings add up to 1.00 ms of the picture's "
                         "21.00 ms (5 %), the parts' (")) == 0 &&
              strstr(line, ") to 2.50 ms (12 %); what neither holds") != NULL,
          "sum: %s", line);
    ico_bench_csv_header(line, sizeof(line));
    CHECK(strncmp(line, "frame,kind,number,variant,knock,removed,passes,", 47) == 0, "csv head");
    ico_bench_csv_row(line, sizeof(line), &run, 1, &res[1], &d);
    CHECK(strcmp(line, "2,1,1234,\"without the fog\",1,7,14,500,25000,18.000,18.000,18.000,3,"
                       "17.000,17.000,17.000,3,6.000,-2.500,-2.500,-2.500,1,1.000,lamps,1,3,0,1,"
                       "0,1,0.00,0.00,0.000,0.0,0.0,0.00,0.00,0.000,0.000,0.000,0.000,0,0.000,"
                       "0.000,0,0,0,none,none,0.000,0.000,0.000,0,-1,-1") == 0,
          "csv row: %s", line);
    /* the GPU stamps: none timed is not known, not "no" (the head line is
       written after the run) */
    ico_bench_head_line(line, sizeof(line), &run, 1500, 9000, "mailbox", 0);
    CHECK(strstr(line, "; GPU stamps no") != NULL, "head without stamps: %s", line);
    ico_bench_head_line(line, sizeof(line), &run, 1500, 9000, "mailbox", -1);
    CHECK(strstr(line, "; GPU stamps not known (no replay was timed)") != NULL,
          "head with nothing timed: %s", line);
    /* a cut buffer stays terminated */
    char small[16];
    ico_bench_variant_line(small, sizeof(small), &run, 1, &res[1]);
    CHECK(strlen(small) < sizeof(small), "a short buffer");
}

/* the paired schedule's sample: a picture time, the passes, the MB loaded,
   excluded or not */
static void pairSample(IcoBenchRun *run, int b, float pic, uint32_t passes, float loadMB,
                       int excluded)
{
    IcoBenchSample *s = &run->s[b][run->ns[b]++];
    memset(s, 0, sizeof(*s));
    s->pictureMs = pic;
    s->passes = passes;
    s->draws = 100;
    s->loadMB = loadMB;
    s->storeMB = 30.0f;
    s->areaMpx = 4.5f;
    s->excluded = (uint8_t)excluded;
    run->excluded += (uint32_t)excluded;
}

/* the paired schedule (ico_bench_schedule_pairs: ABBA, a serial an
   alternation) and its arithmetic (each row's replay less its alternation's
   baseline replay at the same place, an excluded one's place left out; the
   median and quartiles of those, each alternation's median for the range),
   the check counters against the baseline's, the flags, the lines and the
   CSV's new columns after the old ones */
static void testPairs(void)
{
    IcoBenchBlock b[64];
    const int n = ico_bench_schedule_pairs(4, 3, b, 64);
    CHECK(n == 18, "3 rows, 3 alternations, 2 halves: 18 blocks (%d)", n);
    static const uint8_t want[6][3] = {{0, 0, 1}, {1, 0, 1}, {1, 1, 2},
                                       {0, 1, 2}, {0, 2, 3}, {1, 2, 3}};
    for (int i = 0; i < 6 && i < n; i++) {
        CHECK(b[i].variant == want[i][0] && b[i].round == want[i][1] && b[i].pair == want[i][2],
              "block %d: variant %u round %u pair %u, want %u %u %u", i, b[i].variant, b[i].round,
              b[i].pair, want[i][0], want[i][1], want[i][2]);
    }
    CHECK(n == 18 && b[6].variant == 0 && b[7].variant == 2 && b[7].pair == 4 &&
              b[17].variant == 3 && b[17].pair == 9,
          "row 2 from serial 4, row 3's last half the row's (%u %u %u)", b[7].variant, b[7].pair,
          b[17].pair);
    CHECK(ico_bench_schedule_pairs(1, 3, b, 64) == 1 && b[0].variant == 0 && b[0].pair == 0,
          "the baseline alone: one block");
    CHECK(ico_bench_schedule_pairs(0, 3, b, 64) == 0, "no variant");
    CHECK(ico_bench_schedule_pairs(4, 0, b, 64) == 0, "no alternation");
    CHECK(ico_bench_schedule_pairs(4, ICO_BENCH_PAIRS_MAX + 1, b, 64) == 0, "too many");
    CHECK(ico_bench_schedule_pairs(4, 3, b, 17) == 0, "no room");
    static IcoBenchBlock big[ICO_BENCH_BLOCKS];
    CHECK(ico_bench_schedule_pairs(ICO_BENCH_VARIANTS, ICO_BENCH_PAIRS_MAX, big, ICO_BENCH_BLOCKS) >
              0,
          "the largest paired schedule fits");

    static IcoBenchRun run;
    memset(&run, 0, sizeof(run));
    run.frame = 1;
    run.frames = 1;
    run.kind = ICO_BENCH_PLAY3;
    run.number = 77;
    run.w = 2;
    run.k = 3;
    run.pairs = 2;
    run.nVariants = 4;
    snprintf(run.info[0].name, sizeof(run.info[0].name), "baseline");
    snprintf(run.info[1].name, sizeof(run.info[1].name), "the softening not drawn");
    run.info[1].removes = 1;
    run.info[1].fam = ICO_BENCH_FAM_EFFECTS;
    snprintf(run.info[2].name, sizeof(run.info[2].name), "list 3: the count not drawn");
    run.info[2].removes = 1;
    run.info[2].pin = 1;
    run.info[2].fam = ICO_BENCH_FAM_SHADOWS;
    snprintf(run.info[3].name, sizeof(run.info[3].name), "an entry the other way");
    run.info[3].fam = ICO_BENCH_FAM_SCENE;
    run.nBlocks = ico_bench_schedule_pairs(4, 2, run.block, ICO_BENCH_BLOCKS);
    CHECK(run.nBlocks == 12, "12 blocks (%d)", run.nBlocks);
    /* row 1: alternation 1 A B (A's third replay excluded), alternation 2 B A */
    pairSample(&run, 0, 20.0f, 14, 50.0f, 0);
    pairSample(&run, 0, 21.0f, 14, 50.0f, 0);
    pairSample(&run, 0, 99.0f, 14, 50.0f, 1);
    pairSample(&run, 1, 18.0f, 13, 40.0f, 0);
    pairSample(&run, 1, 18.0f, 13, 40.0f, 0);
    pairSample(&run, 1, 19.0f, 13, 40.0f, 0);
    pairSample(&run, 2, 19.0f, 13, 40.0f, 0);
    pairSample(&run, 2, 18.0f, 13, 40.0f, 0);
    pairSample(&run, 2, 18.0f, 13, 40.0f, 0);
    pairSample(&run, 3, 21.0f, 14, 50.0f, 0);
    pairSample(&run, 3, 21.0f, 14, 50.0f, 0);
    pairSample(&run, 3, 20.0f, 14, 50.0f, 0);
    /* row 2: slower by 3 with a pass and a load more though it removes work */
    for (int j = 0; j < 3; j++) {
        pairSample(&run, 4, 21.0f, 14, 50.0f, 0);
        pairSample(&run, 5, j == 2 ? 25.0f : 24.0f, 15, 66.7f, 0);
        pairSample(&run, 6, j == 0 ? 23.0f : 24.0f, 15, 66.7f, 0);
        pairSample(&run, 7, j == 0 ? 20.0f : 21.0f, 14, 50.0f, 0);
    }
    /* row 3: -1 in one alternation, +1 in the other: inside the noise */
    for (int j = 0; j < 3; j++) {
        pairSample(&run, 8, 20.0f, 14, 50.0f, 0);
        pairSample(&run, 9, 19.0f, 14, 50.0f, 0);
        pairSample(&run, 10, 21.0f, 14, 50.0f, 0);
        pairSample(&run, 11, 20.0f, 14, 50.0f, 0);
    }
    IcoBenchResult res[4];
    IcoBenchDrift d;
    ico_bench_results(&run, res, &d);
    /* row 1's differences: -2, -3 (the third place left out), then -2, -3, -2 */
    CHECK(res[1].pair.n == 5 && near(res[1].pair.median, -2.0) && near(res[1].pair.q1, -3.0) &&
              near(res[1].pair.q3, -2.0),
          "row 1 paired: n %d median %f IQR %f %f", res[1].pair.n, res[1].pair.median,
          res[1].pair.q1, res[1].pair.q3);
    CHECK(res[1].pairRuns == 2 && near(res[1].pairLo, -2.5) && near(res[1].pairHi, -2.0),
          "row 1 alternations: %d, %f to %f", res[1].pairRuns, res[1].pairLo, res[1].pairHi);
    CHECK(near(res[1].dPasses, -1.0) && near(res[1].dLoadMB, -10.0) && near(res[1].dStoreMB, 0.0),
          "row 1 counters: passes %f loaded %f stored %f", res[1].dPasses, res[1].dLoadMB,
          res[1].dStoreMB);
    /* the old delta on the same blocks: each half against its alternation's
       baseline half (18 - 20.5, 18 - 21) */
    CHECK(res[1].deltaRounds == 2 && near(res[1].delta, -2.75) && near(res[1].deltaLo, -3.0) &&
              near(res[1].deltaHi, -2.5),
          "row 1 delta %f (%d: %f to %f)", res[1].delta, res[1].deltaRounds, res[1].deltaLo,
          res[1].deltaHi);
    CHECK(res[1].flags == 0, "row 1: no flag (0x%x)", res[1].flags);
    CHECK(res[2].pair.n == 6 && near(res[2].pair.median, 3.0) && near(res[2].pairLo, 3.0) &&
              near(res[2].pairHi, 3.0) && near(res[2].dPasses, 1.0) &&
              fabs(res[2].dLoadMB - 16.7) < 1e-4,
          "row 2: median %f passes %f loaded %f", res[2].pair.median, res[2].dPasses,
          res[2].dLoadMB);
    CHECK(res[2].flags ==
              (ICO_BENCH_FLAG_PASSES_UP | ICO_BENCH_FLAG_LOAD_UP | ICO_BENCH_FLAG_SLOWER),
          "row 2 flagged: 0x%x", res[2].flags);
    CHECK(res[3].flags == ICO_BENCH_FLAG_NOISE && near(res[3].pairLo, -1.0) &&
              near(res[3].pairHi, 1.0),
          "row 3 inside the noise: 0x%x (%f to %f)", res[3].flags, res[3].pairLo, res[3].pairHi);
    /* the same differences for a row that leaves nothing out: never more
       than the noise flag */
    CHECK(ico_bench_flags_of(&res[2], 0) == 0, "not a removing row: no contradiction");
    char words[96];
    CHECK(strcmp(ico_bench_flag_words(res[2].flags | ICO_BENCH_FLAG_NOISE, words, sizeof(words)),
                 "inside_noise+passes_up+loaded_up+slower") == 0 &&
              strcmp(ico_bench_flag_words(0, words, sizeof(words)), "none") == 0,
          "flag words: %s", words);
    CHECK(res[0].pic.n == 17, "the baseline: every kept replay of its halves (%d)", res[0].pic.n);

    char line[2048];
    ico_bench_head_line(line, sizeof(line), &run, 900, 6000, "mailbox", 1);
    CHECK(strcmp(line, "bench: frame 1 of 1: the first room in play (stage 3, the player in "
                       "control; the motion blur where its switch is on) (frame 77, 900 commands, "
                       "6000 KB): 4 variants, 2 alternations a row of the baseline's half and the "
                       "row's (ABBA), each 2 replays passed over after the switch and 3 timed; "
                       "present mode mailbox; GPU stamps yes") == 0,
          "paired head: %s", line);
    ico_bench_variant_line(line, sizeof(line), &run, 2, &res[2]);
    CHECK(strstr(line, " | against its baselines: passes +1, draws +0, loaded +16.7 MB, stored "
                       "+0.0 MB, pass area +0.00 Mpx | paired +3.00 ms (IQR +3.00 to +3.00, n 6; "
                       "alternations +3.00 to +3.00, 2) | pinned: its commands passed over at "
                       "the replay, every plan the baseline's | FLAGGED, not what its name says: "
                       "passes_up+loaded_up+slower") != NULL,
          "row 2's line: %s", line);
    ico_bench_variant_line(line, sizeof(line), &run, 3, &res[3]);
    CHECK(strstr(line, "| inside the noise") != NULL && strstr(line, "FLAGGED") == NULL,
          "row 3's line: %s", line);
    ico_bench_csv_header(line, sizeof(line));
    CHECK(strcmp(line, "frame,kind,number,variant,knock,removed,passes,draws,triangles,picture_ms,"
                       "picture_q1,picture_q3,picture_n,gpu_ms,gpu_q1,gpu_q3,gpu_n,wait_ms,"
                       "delta_ms,delta_lo_ms,delta_hi_ms,delta_rounds,drift_ms,plan,no_volume,"
                       "empty_composites,merged,crack_fills,present_scene,excluded,loaded_mb,"
                       "stored_mb,area_mpx,d_passes,d_draws,d_loaded_mb,d_stored_mb,d_area_mpx,"
                       "pair_ms,pair_q1_ms,pair_q3_ms,pair_n,pair_lo_ms,pair_hi_ms,pair_runs,"
                       "removes,pinned,families,flags,cal_ms,cal_q1_ms,cal_q3_ms,cal_n,gpu_mhz,"
                       "gpu_busy") == 0,
          "csv head: the old 30 columns first, the new after: %s", line);
    ico_bench_csv_row(line, sizeof(line), &run, 2, &res[2], &d);
    const char *tail = strstr(line, ",none,0,0,0,0,0,1,");
    CHECK(tail != NULL && strcmp(tail, ",none,0,0,0,0,0,1,66.70,30.00,4.500,1.0,0.0,16.70,0.00,"
                                       "0.000,3.000,3.000,3.000,6,3.000,3.000,2,1,1,shadows,"
                                       "passes_up+loaded_up+slower,0.000,0.000,0.000,0,-1,-1") == 0,
          "csv row 2: %s", line);

    /* a row that replaces draws (the reduction rows): the draws it replaced
       counted on its line; none replaced flags it replaced_none, none in
       some timed replays replaced_part (row 3's own blocks: 9 and 10) */
    CHECK(run.block[9].variant == 3 && run.block[10].variant == 3, "row 3's blocks 9 and 10");
    run.info[3].replaces = 1;
    ico_bench_results(&run, res, &d);
    CHECK(res[3].replaced == 0 && res[3].replacedIn == 0 &&
              res[3].flags == (ICO_BENCH_FLAG_NOISE | ICO_BENCH_FLAG_REPLACED_NONE),
          "row 3 replaced none: 0x%x", res[3].flags);
    ico_bench_variant_line(line, sizeof(line), &run, 3, &res[3]);
    CHECK(strstr(line, " | replaced 0 draws by its own body in 0 of 6 timed replays") != NULL &&
              strstr(line, "FLAGGED, not what its name says: replaced_none") != NULL,
          "row 3's line, none replaced: %s", line);
    ico_bench_csv_row(line, sizeof(line), &run, 3, &res[3], &d);
    CHECK(strstr(line, ",inside_noise+replaced_none") != NULL, "csv row 3, none replaced: %s",
          line);
    for (int j = 0; j < 3; j++) {
        run.s[9][j].replaced = 2;
    }
    ico_bench_results(&run, res, &d);
    CHECK(res[3].replaced == 6 && res[3].replacedIn == 3 &&
              res[3].flags == (ICO_BENCH_FLAG_NOISE | ICO_BENCH_FLAG_REPLACED_PART),
          "row 3 replaced in half: %u in %d, 0x%x", res[3].replaced, res[3].replacedIn,
          res[3].flags);
    for (int j = 0; j < 3; j++) {
        run.s[10][j].replaced = 1;
    }
    ico_bench_results(&run, res, &d);
    ico_bench_variant_line(line, sizeof(line), &run, 3, &res[3]);
    CHECK(res[3].replaced == 9 && res[3].replacedIn == 6 && res[3].flags == ICO_BENCH_FLAG_NOISE &&
              strstr(line, " | replaced 9 draws by its own body in 6 of 6 timed replays") != NULL,
          "row 3 replaced in every replay: 0x%x, %s", res[3].flags, line);
    CHECK(strcmp(ico_bench_flag_words(ICO_BENCH_FLAG_REPLACED_NONE | ICO_BENCH_FLAG_REPLACED_PART,
                                      words, sizeof(words)),
                 "replaced_none+replaced_part") == 0,
          "replaced words: %s", words);
    /* a row that does not replace draws: no count, no such flag */
    CHECK(res[2].flags ==
              (ICO_BENCH_FLAG_PASSES_UP | ICO_BENCH_FLAG_LOAD_UP | ICO_BENCH_FLAG_SLOWER),
          "row 2 unchanged: 0x%x", res[2].flags);
    /* the calibration pass (port/render/rd_gpuclock.h): row 3's block 9 timed it (1.0, 1.2,
       1.4 ms) with the clock read (427, 427, 585 MHz) and busy 80 %; block 10 not (a
       replay without its stamps): the median of the three, the clock's and busy's medians on
       the line and in the CSV's last columns; row 2 none: no clause, 0 and -1 there */
    for (int j = 0; j < 3; j++) {
        run.s[9][j].calValid = 1;
        run.s[9][j].calMs = 1.0f + 0.2f * (float)j;
        run.s[9][j].mhz = (int16_t)(j < 2 ? 427 : 585);
        run.s[9][j].busy = 80;
        run.s[9][j].busyValid = 1;
    }
    ico_bench_results(&run, res, &d);
    CHECK(res[3].cal.n == 3 && res[3].cal.median > 1.199 && res[3].cal.median < 1.201 &&
              res[3].mhz == 427.0 && res[3].busy == 80.0 && res[2].cal.n == 0 &&
              res[2].mhz == -1.0 && res[2].busy == -1.0,
          "calibration: row 3 n %d median %.3f clock %.0f busy %.0f; row 2 n %d clock %.0f",
          res[3].cal.n, res[3].cal.median, res[3].mhz, res[3].busy, res[2].cal.n, res[2].mhz);
    ico_bench_variant_line(line, sizeof(line), &run, 3, &res[3]);
    CHECK(strstr(line, " | calibration 1.200 ms (1.100-1.300, n 3) | GPU clock 427 MHz | GPU busy "
                       "80 % | ") != NULL,
          "row 3's line, the calibration: %s", line);
    ico_bench_variant_line(line, sizeof(line), &run, 2, &res[2]);
    CHECK(strstr(line, "calibration") == NULL && strstr(line, "GPU clock") == NULL,
          "row 2's line, no calibration: %s", line);
    ico_bench_csv_row(line, sizeof(line), &run, 3, &res[3], &d);
    const char *calCols = ",1.200,1.100,1.300,3,427,80";
    CHECK(strlen(line) > strlen(calCols) &&
              strcmp(line + strlen(line) - strlen(calCols), calCols) == 0,
          "csv row 3, the calibration's columns last: %s", line);
}

/* the rows a host chooses (bench_rows.h) */
static void testRows(void)
{
    IcoBenchRows r;
    char why[256], words[256];
    CHECK(ico_bench_rows_parse(NULL, &r, why, sizeof(why)) == 0 && !r.any &&
              strcmp(r.text, "all") == 0,
          "no ROWS: every row");
    CHECK(ico_bench_rows_match(&r, "list 0: textures nearest", ICO_BENCH_FAM_SCENE) &&
              ico_bench_rows_match(NULL, "x", 0),
          "every row matches without a choice");
    CHECK(ico_bench_rows_parse("effects+Motion_Blur_Off", &r, why, sizeof(why)) == 0 && r.any &&
              r.fam == ICO_BENCH_FAM_EFFECTS && r.nWords == 1 &&
              strcmp(r.word[0], "motion blur off") == 0,
          "a family and a part of a name (%s)", why);
    CHECK(ico_bench_rows_match(&r, "the softening not drawn (priced)", ICO_BENCH_FAM_EFFECTS),
          "a row of the family");
    CHECK(!ico_bench_rows_match(&r, "list 3: the shadow count's pass not drawn (priced)",
                                ICO_BENCH_FAM_SHADOWS),
          "a row of another family");
    CHECK(ico_bench_rows_parse("glow,the_motion_blur_off", &r, why, sizeof(why)) == 0 &&
              ico_bench_rows_match(&r, "The motion blur off: no swap, no draw",
                                   ICO_BENCH_FAM_EFFECTS) &&
              !ico_bench_rows_match(&r, "the motion blur by fx_sprite_ps", ICO_BENCH_FAM_EFFECTS) &&
              ico_bench_rows_match(&r, "baseline", 0),
          "a part of a name, without case; the baseline always");
    CHECK(strcmp(ico_bench_rows_words(&r, words, sizeof(words)),
                 "glow, rows named like \"the motion blur off\"") == 0,
          "words: %s", words);
    CHECK(ico_bench_rows_parse("glow+all", &r, why, sizeof(why)) == 0 && !r.any &&
              strcmp(ico_bench_rows_words(&r, words, sizeof(words)), "every row") == 0,
          "all: every row");
    CHECK(strcmp(
              ico_bench_fam_words(ICO_BENCH_FAM_SCENE | ICO_BENCH_FAM_NODUAL, words, sizeof(words)),
              "scene+nodual") == 0 &&
              strcmp(ico_bench_fam_words(0, words, sizeof(words)), "none") == 0,
          "family words: %s", words);
    CHECK(ico_bench_rows_parse("glow++scene", &r, why, sizeof(why)) == -1 &&
              strstr(why, "an empty item") != NULL,
          "an empty item: %s", why);
    CHECK(ico_bench_rows_parse("a+b+c+d+e+f+g+h+i", &r, why, sizeof(why)) == -1 &&
              strstr(why, "more than 8") != NULL,
          "too many parts: %s", why);
    CHECK(ico_bench_rows_parse("this_part_of_a_name_is_much_longer_than_its_bound_of_47", &r, why,
                               sizeof(why)) == -1 &&
              strstr(why, "longer than") != NULL,
          "a part too long: %s", why);
    CHECK(ico_bench_rows_parse("glow scene", &r, why, sizeof(why)) == -1 && strstr(why, "' '"),
          "a space: %s", why);
    /* the floor's rows (port/render/rd_floor.h): a family of their own, in every choice's all */
    CHECK(
        ico_bench_rows_parse("floor", &r, why, sizeof(why)) == 0 && r.any &&
            r.fam == ICO_BENCH_FAM_FLOOR && r.nWords == 0 &&
            ico_bench_rows_match(&r, "floor A: lists 0-2, the reduction and the present",
                                 ICO_BENCH_FAM_FLOOR) &&
            !ico_bench_rows_match(&r, "the softening not drawn (priced)", ICO_BENCH_FAM_EFFECTS) &&
            ico_bench_rows_match(&r, "a planted fault", ICO_BENCH_FAM_ALL),
        "floor: its rows alone (%s)", why);
    CHECK(strcmp(ico_bench_fam_words(ICO_BENCH_FAM_ALL, words, sizeof(words)),
                 "effects+scene+shadows+glow+nodual+floor+adreno+vfetch") == 0 &&
              strcmp(ico_bench_rows_words(&r, words, sizeof(words)), "floor") == 0,
          "the floor's words: %s", words);
    /* offered only where ROWS takes them: not without ROWS, not under all */
    CHECK(ico_bench_rows_offer(&r, "floor E: every list's actions passed over",
                               ICO_BENCH_FAM_FLOOR) &&
              !ico_bench_rows_offer(NULL, "floor E: every list's actions passed over",
                                    ICO_BENCH_FAM_FLOOR) &&
              ico_bench_rows_offer(NULL, "the softening not drawn", ICO_BENCH_FAM_EFFECTS) &&
              ico_bench_rows_offer(NULL, "a planted fault", ICO_BENCH_FAM_ALL),
          "the floor's rows offered under floor alone");
    CHECK(ico_bench_rows_parse("all", &r, why, sizeof(why)) == 0 &&
              !ico_bench_rows_offer(&r, "floor A: lists 0-2", ICO_BENCH_FAM_FLOOR) &&
              ico_bench_rows_parse("effects+floor_E", &r, why, sizeof(why)) == 0 &&
              ico_bench_rows_offer(&r, "floor E: every list's actions passed over",
                                   ICO_BENCH_FAM_FLOOR) &&
              !ico_bench_rows_offer(&r, "floor A: lists 0-2", ICO_BENCH_FAM_FLOOR),
          "all leaves them out; a part of a name takes its row");
    /* the adreno rows (port/render/rd_adreno_rows.h): a family of their own, offered as the
       floor's, only where ROWS takes them */
    CHECK(ico_bench_rows_parse("adreno", &r, why, sizeof(why)) == 0 && r.any &&
              r.fam == ICO_BENCH_FAM_ADRENO && r.nWords == 0 &&
              ico_bench_rows_offer(&r, "adreno: the same empty draw at list 2's end",
                                   ICO_BENCH_FAM_ADRENO) &&
              !ico_bench_rows_offer(&r, "floor E: every list's actions passed over",
                                    ICO_BENCH_FAM_FLOOR) &&
              !ico_bench_rows_offer(&r, "the softening not drawn", ICO_BENCH_FAM_EFFECTS) &&
              !ico_bench_rows_offer(NULL, "adreno: the same empty draw at list 2's end",
                                    ICO_BENCH_FAM_ADRENO) &&
              strcmp(ico_bench_rows_words(&r, words, sizeof(words)), "adreno") == 0,
          "adreno: its rows alone, never without ROWS (%s)", why);
    CHECK(ico_bench_rows_parse("all", &r, why, sizeof(why)) == 0 &&
              !ico_bench_rows_offer(&r, "adreno: lists 0-2's blended draws without their Z write",
                                    ICO_BENCH_FAM_ADRENO) &&
              ico_bench_rows_parse("floor+adreno", &r, why, sizeof(why)) == 0 &&
              r.fam == (ICO_BENCH_FAM_FLOOR | ICO_BENCH_FAM_ADRENO) &&
              ico_bench_rows_offer(&r, "adreno: lists 0-2's blended draws without their Z write",
                                   ICO_BENCH_FAM_ADRENO),
          "all leaves the adreno rows out; floor+adreno takes both");
    /* the vertex fetch rows (port/render/rd_vfetch_rows.h): a family of their own, offered as
       the adreno rows, and not under adreno: its runs keep their rows */
    CHECK(ico_bench_rows_parse("vfetch", &r, why, sizeof(why)) == 0 && r.any &&
              r.fam == ICO_BENCH_FAM_VFETCH && r.nWords == 0 &&
              ico_bench_rows_offer(&r, "vfetch b: storage-block gather of vu_main_vs's reads",
                                   ICO_BENCH_FAM_VFETCH) &&
              !ico_bench_rows_offer(&r, "adreno: the same empty draw at list 2's end",
                                    ICO_BENCH_FAM_ADRENO) &&
              !ico_bench_rows_offer(NULL, "vfetch b: storage-block gather of vu_main_vs's reads",
                                    ICO_BENCH_FAM_VFETCH) &&
              strcmp(ico_bench_rows_words(&r, words, sizeof(words)), "vfetch") == 0 &&
              ico_bench_rows_parse("adreno", &r, why, sizeof(why)) == 0 &&
              !ico_bench_rows_offer(&r, "vfetch b: storage-block gather of vu_main_vs's reads",
                                    ICO_BENCH_FAM_VFETCH) &&
              ico_bench_rows_parse("all", &r, why, sizeof(why)) == 0 &&
              !ico_bench_rows_offer(&r, "vfetch a: plain vertex attributes", ICO_BENCH_FAM_VFETCH),
          "vfetch: its rows alone, not under adreno or all, never without ROWS (%s)", why);
}

/* the floor's account (ico_bench_floor_line): each layer over the nearest one below it the run
   has, the spread from the two rows' quartiles, the running total; the baseline closes the
   picture and the passes; the other rows against A or the baseline */
static void testFloor(void)
{
    static IcoBenchRun run;
    memset(&run, 0, sizeof(run));
    run.frame = 2;
    run.pairs = 3;
    run.nVariants = 7;
    static IcoBenchResult res[7];
    memset(res, 0, sizeof(res));
    char line[1024];
    snprintf(run.info[0].name, sizeof(run.info[0].name), "baseline");
    CHECK(ico_bench_floor_line(line, sizeof(line), &run, res, 0) == 0 && line[0] == '\0',
          "no floor row: no account");

    /* the rows' places and paired differences (median, quartiles) */
    static const struct {
        int place;
        double m, q1, q3;
    } rows[6] = {
        {ICO_BENCH_FLOOR_A, -20.0, -21.0, -19.0},  {ICO_BENCH_FLOOR_C, -38.0, -39.0, -37.0},
        {ICO_BENCH_FLOOR_L3, -14.0, -15.0, -13.0}, {ICO_BENCH_FLOOR_E, -44.0, -45.0, -43.0},
        {ICO_BENCH_FLOOR_D, -40.0, -41.0, -39.0},  {ICO_BENCH_FLOOR_X_COLOR, 2.0, 1.5, 2.5}};

    res[0].pic.median = 48.0;
    for (int v = 1; v < 7; v++) {
        run.info[v].floor = (uint8_t)rows[v - 1].place;
        run.info[v].fam = ICO_BENCH_FAM_FLOOR;
        res[v].pair.n = 12;
        res[v].pair.median = rows[v - 1].m;
        res[v].pair.q1 = rows[v - 1].q1;
        res[v].pair.q3 = rows[v - 1].q3;
    }
    res[4].flags = ICO_BENCH_FLAG_NOISE;
    res[6].dLoadMB = 16.7;
    res[6].dStoreMB = 16.7;
    res[6].dPasses = 1.0;
    static const char *const want[] = {
        "bench: frame 2 | floor: the account of a picture of 48.00 ms (the baseline's median, 6 "
        "floor rows): each row is the picture with layers left out, built on the one below; a "
        "layer's time is its row's paired difference against the baseline less the one below's, "
        "the spread from their quartiles",
        "bench: frame 2 | floor | the picture: the passes of lists 0 to 2 and DISPLAY's with "
        "nothing drawn in them, and the present (C) | 10.00 ms (9.00 to 11.00) | 10.00 ms of 48.00 "
        "so far | passes +0, draws +0, loaded +0.0 MB, stored +0.0 MB",
        "bench: frame 2 | floor | the picture: + list 0's draws (A: lists 0 to 2, the reduction, "
        "the present) (A) | adds +18.00 ms over C (+16.00 to +20.00) | 28.00 ms of 48.00 so far | "
        "passes +0, draws +0, loaded +0.0 MB, stored +0.0 MB",
        "bench: frame 2 | floor | the picture: + list 3, the shadows (A3) | adds +6.00 ms over A "
        "(+4.00 to +8.00) | 34.00 ms of 48.00 so far | passes +0, draws +0, loaded +0.0 MB, stored "
        "+0.0 MB",
        "bench: frame 2 | floor | the picture: + lists 11 and 12 (the baseline) (baseline) | adds "
        "+14.00 ms over A3 (+13.00 to +15.00) | 48.00 ms of 48.00 so far | passes +0, draws +0, "
        "loaded +0.0 MB, stored +0.0 MB",
        "bench: frame 2 | floor | the passes: every list's actions passed over: the uploads, the "
        "vertex pre-pass and the present (E) | 4.00 ms (3.00 to 5.00) | 4.00 ms of 48.00 so far | "
        "passes +0, draws +0, loaded +0.0 MB, stored +0.0 MB | its row inside_noise",
        "bench: frame 2 | floor | the passes: + every pass of the lists begun, loaded, cleared and "
        "stored, nothing drawn in them (D) | adds +4.00 ms over E (+2.00 to +6.00) | 8.00 ms of "
        "48.00 so far | passes +0, draws +0, loaded +0.0 MB, stored +0.0 MB",
        "bench: frame 2 | floor | the passes: + every draw of the lists (the baseline) (baseline) | "
        "adds +40.00 ms over D (+39.00 to +41.00) | 48.00 ms of 48.00 so far | passes +0, draws "
        "+0, loaded +0.0 MB, stored +0.0 MB",
        "bench: frame 2 | floor | the loads and stores: one pass more loading and storing SCENE's "
        "colour, nothing drawn (X-colour) | changes +2.00 ms over the baseline (+1.50 to +2.50) | "
        "passes +1, draws +0, loaded +16.7 MB, stored +16.7 MB",
    };
    const int nWant = (int)(sizeof(want) / sizeof(want[0]));
    for (int i = 0; i < nWant; i++) {
        CHECK(ico_bench_floor_line(line, sizeof(line), &run, res, i) > 0 &&
                  strcmp(line, want[i]) == 0,
              "floor line %d:\n  got  %s\n  want %s", i, line, want[i]);
    }
    CHECK(ico_bench_floor_line(line, sizeof(line), &run, res, nWant) == 0, "past the last line");
    /* the rounds' schedule: the deltas and their range */
    run.pairs = 0;
    for (int v = 1; v < 7; v++) {
        res[v].pair.n = 0;
        res[v].delta = rows[v - 1].m;
        res[v].deltaLo = rows[v - 1].q1;
        res[v].deltaHi = rows[v - 1].q3;
        res[v].deltaRounds = 2;
    }
    CHECK(ico_bench_floor_line(line, sizeof(line), &run, res, 0) > 0 &&
              strstr(line, "rounds' difference against the baseline") != NULL &&
              strstr(line, "the spread from their ranges") != NULL &&
              ico_bench_floor_line(line, sizeof(line), &run, res, 2) > 0 &&
              strstr(line, "| adds +18.00 ms over C (+16.00 to +20.00) |") != NULL,
          "the rounds' account: %s", line);
    /* lists 1 and 2's work: a row of theirs against A, not the baseline */
    memset(res, 0, sizeof(res));
    memset(&run, 0, sizeof(run));
    run.frame = 2;
    run.pairs = 3;
    run.nVariants = 3;
    res[0].pic.median = 48.0;
    run.info[1].floor = (uint8_t)ICO_BENCH_FLOOR_A;
    run.info[2].floor = (uint8_t)ICO_BENCH_FLOOR_B2;
    for (int v = 1; v < 3; v++) {
        run.info[v].fam = ICO_BENCH_FAM_FLOOR;
        res[v].pair.n = 12;
        res[v].pair.median = v == 1 ? -20.0 : -30.0;
        res[v].pair.q1 = res[v].pair.median - 1.0;
        res[v].pair.q3 = res[v].pair.median + 1.0;
    }
    CHECK(ico_bench_floor_line(line, sizeof(line), &run, res, 3) > 0 &&
              strstr(line, "bench: frame 2 | floor | lists 1 and 2's work: A less list 2's draws "
                           "(its passes kept) (A-L2) | changes -10.00 ms over A (-12.00 to "
                           "-8.00) |") == line,
          "list 2's row against A: %s", line);
    CHECK(ico_bench_floor_line(line, sizeof(line), &run, res, 4) == 0, "past the last line: %s",
          line);
}

/* the skip (the phone's pause bench "skipped by a tap" 0.2-0.3 s in: the
   touch that opened the pause): only a new press at least the guard after
   the start skips; one from before it, inside the guard, a key's repeat or
   one with no moment is passed over */
static void testSkip(void)
{
    const uint64_t start = 5000000000ull, g = ICO_BENCH_SKIP_GUARD_NS;
    CHECK(g == 500000000ull, "the guard is half a second");
    CHECK(ico_bench_input_verdict(start - 1, start, 0) == ICO_BENCH_INPUT_BEFORE, "before");
    CHECK(ico_bench_input_verdict(start - 300000000ull, start, 0) == ICO_BENCH_INPUT_BEFORE,
          "the pause's own touch, 0.3 s before");
    CHECK(ico_bench_input_verdict(0, start, 0) == ICO_BENCH_INPUT_BEFORE, "no moment");
    CHECK(ico_bench_input_verdict(start, start, 0) == ICO_BENCH_INPUT_GUARD, "at the start");
    CHECK(ico_bench_input_verdict(start + 200000000ull, start, 0) == ICO_BENCH_INPUT_GUARD,
          "0.2 s in (the phone's)");
    CHECK(ico_bench_input_verdict(start + g - 1, start, 0) == ICO_BENCH_INPUT_GUARD,
          "just inside the guard");
    CHECK(ico_bench_input_verdict(start + g, start, 0) == ICO_BENCH_INPUT_SKIPS, "at the guard");
    CHECK(ico_bench_input_verdict(start + 9000000000ull, start, 0) == ICO_BENCH_INPUT_SKIPS,
          "a new press");
    CHECK(ico_bench_input_verdict(start + 9000000000ull, start, 1) == ICO_BENCH_INPUT_REPEAT,
          "a held key's repeat, however late");
    CHECK(strcmp(ico_bench_input_words(ICO_BENCH_INPUT_SKIPS), "a new press") == 0, "words");
    CHECK(strcmp(ico_bench_input_words(ICO_BENCH_INPUT_BEFORE), "from before the bench") == 0,
          "words before");
    CHECK(strcmp(ico_bench_input_words(ICO_BENCH_INPUT_GUARD), "inside the bench's first 0.5 s") ==
              0,
          "words guard");
    CHECK(strcmp(ico_bench_input_words(ICO_BENCH_INPUT_REPEAT), "a held key's repeat") == 0,
          "words repeat");
    CHECK(strcmp(ico_bench_input_words(7), "?") == 0, "words unknown");
}

static void testStagePick(void)
{
    IcoBenchPick p;
    ico_bench_pick_init(&p);
    CHECK(ico_bench_stage_kind(42, 42, 43, 45, 3, 40) == ICO_BENCH_BOAT &&
              ico_bench_stage_kind(45, 42, 43, 45, 3, 40) == ICO_BENCH_HALL45 &&
              ico_bench_stage_kind(3, 42, 43, 45, 3, 40) == ICO_BENCH_ROOM3 &&
              ico_bench_stage_kind(40, 42, 43, 45, 3, 40) == ICO_BENCH_DEJA &&
              ico_bench_stage_kind(40, 42, 43, 45, 3, -1) == -1 &&
              ico_bench_stage_kind(7, 42, 43, 45, 3, 40) == -1 &&
              ico_bench_stage_kind(-1, -1, 43, 45, 3, -1) == -1,
          "stage kinds");
    uint32_t f = 100;
    int got = -2;
    /* the boat: nothing in its first 600 pictures, however heavy */
    for (uint32_t i = 0; i < ICO_BENCH_BOAT_SETTLE; i++) {
        got = ico_bench_pick_stage(&p, ICO_BENCH_BOAT, i == 10 ? 9000u : 1000u, f++);
        CHECK(got == -1, "boat picture %u armed %d", i + 1, got);
    }
    /* after it: a picture under the stage's most (9000) does not arm, one at
       the most arms */
    got = ico_bench_pick_stage(&p, ICO_BENCH_BOAT, 8000u, f++);
    CHECK(got == -1, "under the most (%d)", got);
    got = ico_bench_pick_stage(&p, ICO_BENCH_BOAT, 9000u, f++);
    CHECK(got == ICO_BENCH_BOAT && p.armedFrame == f - 1, "at the most arms (%d)", got);
    /* armed: nine tenths of the most moves the arm, less does not */
    got = ico_bench_pick_stage(&p, ICO_BENCH_BOAT, 8100u, f++);
    CHECK(got == ICO_BENCH_BOAT && p.armedFrame == f - 1, "0.9 of the most moves it (%d)", got);
    got = ico_bench_pick_stage(&p, ICO_BENCH_BOAT, 8000u, f++);
    CHECK(got == -1 && p.armedFrame == f - 2, "less does not (%d)", got);
    /* the opening's pick outside the opening leaves a scene's arm */
    (void)ico_bench_pick_picture(&p, 0, ICO_BENCH_PLAN_NONE, 0, f);
    CHECK(p.armed == ICO_BENCH_BOAT, "a scene's arm stays outside the opening (%d)", p.armed);
    /* the stage ends before the pump kept it: the arm goes, the boat unused */
    got = ico_bench_pick_stage(&p, ICO_BENCH_HALL43, 10u, f++);
    CHECK(got == -1 && p.armed == -1 && p.stagePics == 1 && !(p.used & (1u << ICO_BENCH_BOAT)),
          "a new stage drops the arm (%d, %u)", p.armed, p.stagePics);
    for (uint32_t i = 1; i < ICO_BENCH_HALL_SETTLE; i++) {
        got = ico_bench_pick_stage(&p, ICO_BENCH_HALL43, 10u, f++);
    }
    CHECK(got == -1, "60 hall pictures (%d)", got);
    got = ico_bench_pick_stage(&p, ICO_BENCH_HALL43, 10u, f++);
    CHECK(got == ICO_BENCH_HALL43, "the 61st arms the hall (%d)", got);
    got = ico_bench_pick_stage(&p, ICO_BENCH_HALL43, 1u, f++);
    CHECK(got == ICO_BENCH_HALL43 && p.armedFrame == f - 1, "a later hall picture moves it");
    ico_bench_pick_done(&p, 1);
    got = ico_bench_pick_stage(&p, ICO_BENCH_HALL43, 10u, f++);
    CHECK(got == -1 && (p.used & (1u << ICO_BENCH_HALL43)), "used (%d)", got);
    /* no scene: nothing; the room after 300 */
    CHECK(ico_bench_pick_stage(&p, -1, 5u, f++) == -1 && p.stageKind == -1, "no scene");
    for (uint32_t i = 0; i < ICO_BENCH_ROOM_SETTLE; i++) {
        got = ico_bench_pick_stage(&p, ICO_BENCH_ROOM3, 5u, f++);
    }
    CHECK(got == -1, "300 room pictures (%d)", got);
    CHECK(ico_bench_pick_stage(&p, ICO_BENCH_ROOM3, 5u, f++) == ICO_BENCH_ROOM3, "the room");
    ico_bench_pick_done(&p, 1);
    /* the deja vu scene: the hall's settle, then armed; a later picture
       moves the arm (the window keeps it where an aura object is drawn) */
    for (uint32_t i = 0; i < ICO_BENCH_HALL_SETTLE; i++) {
        got = ico_bench_pick_stage(&p, ICO_BENCH_DEJA, 5u, f++);
    }
    CHECK(got == -1, "60 deja pictures (%d)", got);
    got = ico_bench_pick_stage(&p, ICO_BENCH_DEJA, 5u, f++);
    CHECK(got == ICO_BENCH_DEJA && p.armedFrame == f - 1, "the 61st arms the deja vu scene (%d)",
          got);
    got = ico_bench_pick_stage(&p, ICO_BENCH_DEJA, 1u, f++);
    CHECK(got == ICO_BENCH_DEJA && p.armedFrame == f - 1, "a later deja picture moves it");
    CHECK(ico_bench_kind_is_scene(ICO_BENCH_BOAT) && ico_bench_kind_is_scene(ICO_BENCH_DEJA) &&
              !ico_bench_kind_is_scene(ICO_BENCH_PAUSE) &&
              !ico_bench_kind_is_scene(ICO_BENCH_PLAY3) && !ico_bench_kind_is_scene(-1),
          "scene kinds");
    CHECK(strcmp(ico_bench_kind_name(ICO_BENCH_DEJA),
                 "the deja vu scene (stage 40, an aura object drawn)") == 0,
          "deja name");
    CHECK(strcmp(ico_bench_kind_name(ICO_BENCH_ROOM3), "the first room (stage 3)") == 0,
          "room name");
}

/* the effects' play picture (ico_bench_pick_effects): none in the opening,
   none before the settle or without all three effects, the first after it
   armed, a later one moving the arm, another kind's arm first, used once
   kept; the words */
static void testEffectsPick(void)
{
    IcoBenchPick p;
    ico_bench_pick_init(&p);
    uint32_t f = 1;
    CHECK(ico_bench_pick_effects(&p, 1, ICO_BENCH_FX_ALL, f++) == -1 && p.playPics == 0,
          "the opening's pictures not counted");
    int got = 0;
    for (uint32_t i = 0; i < ICO_BENCH_EFFECTS_SETTLE; i++) {
        got = ico_bench_pick_effects(&p, 0, ICO_BENCH_FX_ALL, f++);
    }
    CHECK(got == -1 && p.armed == -1, "60 pictures of play (%d)", got);
    got = ico_bench_pick_effects(&p, 0, ICO_BENCH_FX_MBLUR | ICO_BENCH_FX_AURA, f++);
    CHECK(got == -1 && p.armed == -1, "the softening missing (%d)", got);
    got = ico_bench_pick_effects(&p, 0, ICO_BENCH_FX_ALL, f++);
    CHECK(got == ICO_BENCH_EFFECTS && p.armedFrame == f - 1 && p.fxKept == ICO_BENCH_FX_ALL,
          "all three after the settle arm it (%d)", got);
    got = ico_bench_pick_effects(&p, 0, ICO_BENCH_FX_SOFTEN, f++);
    CHECK(got == -1 && p.armed == ICO_BENCH_EFFECTS && p.armedFrame == f - 2,
          "a picture without them leaves the arm (%d)", got);
    got = ico_bench_pick_effects(&p, 0, ICO_BENCH_FX_ALL, f++);
    CHECK(got == ICO_BENCH_EFFECTS && p.armedFrame == f - 1, "a later one moves it (%d)", got);
    /* a scene's arm is not taken while the effects' waits, and the
       effects' is not taken while a scene's waits */
    CHECK(ico_bench_pick_stage(&p, ICO_BENCH_ROOM3, 5u, f++) == -1, "one arm at a time");
    ico_bench_pick_done(&p, 1);
    CHECK((p.used & (1u << ICO_BENCH_EFFECTS)) != 0 && p.armed == -1, "used once kept");
    CHECK(ico_bench_pick_effects(&p, 0, ICO_BENCH_FX_ALL, f++) == -1, "not again");
    IcoBenchPick q;
    ico_bench_pick_init(&q);
    q.armed = ICO_BENCH_BOAT;
    for (uint32_t i = 0; i <= ICO_BENCH_EFFECTS_SETTLE; i++) {
        got = ico_bench_pick_effects(&q, 0, ICO_BENCH_FX_ALL, f++);
    }
    CHECK(got == -1 && q.armed == ICO_BENCH_BOAT, "a scene's arm first (%d)", got);
    char w[96];
    CHECK(strcmp(ico_bench_fx_words(ICO_BENCH_FX_ALL, w, sizeof(w)),
                 "the motion blur, the softening, the aura") == 0,
          "words (%s)", w);
    CHECK(strcmp(ico_bench_fx_words(ICO_BENCH_FX_AURA, w, sizeof(w)), "the aura") == 0,
          "one word (%s)", w);
    CHECK(strcmp(ico_bench_fx_words(0u, w, sizeof(w)), "none") == 0, "none (%s)", w);
    CHECK(strcmp(ico_bench_kind_name(ICO_BENCH_EFFECTS),
                 "a play picture with the effects (the motion blur, the softening and the "
                 "aura, each where its switch is on)") == 0,
          "the kind's name");
    /* the switches: the motion blur Off (the Pixel 4 XL's rc29 and rc30
       logs) leaves it out of the need, and a picture with the softening and
       the aura then arms the kind */
    CHECK(ico_bench_fx_need(1, 1) == ICO_BENCH_FX_ALL, "both on: all three");
    CHECK(ico_bench_fx_need(0, 1) == (ICO_BENCH_FX_SOFTEN | ICO_BENCH_FX_AURA),
          "the motion blur off");
    CHECK(ico_bench_fx_need(0, 0) == ICO_BENCH_FX_AURA, "both off: the aura");
    IcoBenchPick r;
    ico_bench_pick_init(&r);
    CHECK(r.fxNeed == ICO_BENCH_FX_ALL, "the init needs all three");
    r.fxNeed = ico_bench_fx_need(0, 1);
    for (uint32_t i = 0; i < ICO_BENCH_EFFECTS_SETTLE; i++) {
        got = ico_bench_pick_effects(&r, 0, ICO_BENCH_FX_SOFTEN | ICO_BENCH_FX_AURA, f++);
    }
    CHECK(got == -1 && r.armed == -1, "the settle first (%d)", got);
    got = ico_bench_pick_effects(&r, 0, ICO_BENCH_FX_AURA, f++);
    CHECK(got == -1 && r.armed == -1, "the softening still needed (%d)", got);
    got = ico_bench_pick_effects(&r, 0, ICO_BENCH_FX_SOFTEN | ICO_BENCH_FX_AURA, f++);
    CHECK(got == ICO_BENCH_EFFECTS && r.fxKept == (ICO_BENCH_FX_SOFTEN | ICO_BENCH_FX_AURA),
          "the softening and the aura arm it without the motion blur (%d)", got);
}

/* the first room in play (ico_bench_pick_play): counted only in real play
   in the first room's stage, a run of ICO_BENCH_PLAY_SETTLE first, the
   count started anew out of play (a camera shot, a pause) and the arm
   dropped there; the motion blur held where the need asks for it, not
   where its switch is off; one arm at a time; used once kept; its name and
   ICO_BENCH_FRAMES holding every kind but the paused one's twin */
static void testPlayPick(void)
{
    IcoBenchPick p;
    ico_bench_pick_init(&p);
    uint32_t f = 1;
    int got = 0;
    /* the boat and the first room's camera shot: play to the effects' pick,
       not to this one */
    for (uint32_t i = 0; i < 2u * ICO_BENCH_PLAY_SETTLE; i++) {
        got = ico_bench_pick_play(&p, 0, 1, ICO_BENCH_FX_ALL, f++);
    }
    CHECK(got == -1 && p.play3Pics == 0 && p.armed == -1, "the camera shot not counted (%d)", got);
    for (uint32_t i = 0; i < 2u * ICO_BENCH_PLAY_SETTLE; i++) {
        got = ico_bench_pick_play(&p, 1, 0, ICO_BENCH_FX_ALL, f++);
    }
    CHECK(got == -1 && p.play3Pics == 0, "play in another stage not counted (%d)", got);
    for (uint32_t i = 0; i < ICO_BENCH_PLAY_SETTLE; i++) {
        got = ico_bench_pick_play(&p, 1, 1, ICO_BENCH_FX_ALL, f++);
    }
    CHECK(got == -1 && p.armed == -1 && p.play3Pics == ICO_BENCH_PLAY_SETTLE,
          "the settle first (%d)", got);
    got = ico_bench_pick_play(&p, 1, 1, ICO_BENCH_FX_AURA, f++);
    CHECK(got == -1 && p.armed == -1, "the motion blur needed where it is on (%d)", got);
    got = ico_bench_pick_play(&p, 1, 1, ICO_BENCH_FX_ALL, f++);
    CHECK(got == ICO_BENCH_PLAY3 && p.armedFrame == f - 1, "armed after the settle (%d)", got);
    got = ico_bench_pick_play(&p, 1, 1, ICO_BENCH_FX_ALL, f++);
    CHECK(got == ICO_BENCH_PLAY3 && p.armedFrame == f - 1, "a later one moves it (%d)", got);
    CHECK(ico_bench_pick_effects(&p, 0, ICO_BENCH_FX_ALL, f++) == -1 || p.armed == ICO_BENCH_PLAY3,
          "one arm at a time");
    got = ico_bench_pick_play(&p, 0, 1, ICO_BENCH_FX_ALL, f++);
    CHECK(got == -1 && p.armed == -1 && p.play3Pics == 0, "out of play: dropped (%d)", got);
    for (uint32_t i = 0; i <= ICO_BENCH_PLAY_SETTLE; i++) {
        got = ico_bench_pick_play(&p, 1, 1, ICO_BENCH_FX_ALL, f++);
    }
    CHECK(got == ICO_BENCH_PLAY3, "armed again by the next run of play (%d)", got);
    ico_bench_pick_done(&p, 1);
    CHECK((p.used & (1u << ICO_BENCH_PLAY3)) != 0 && p.armed == -1, "used once kept");
    CHECK(ico_bench_pick_play(&p, 1, 1, ICO_BENCH_FX_ALL, f++) == -1, "not again");
    /* the motion blur Off: not needed */
    IcoBenchPick q;
    ico_bench_pick_init(&q);
    q.fxNeed = ico_bench_fx_need(0, 1);
    for (uint32_t i = 0; i <= ICO_BENCH_PLAY_SETTLE; i++) {
        got = ico_bench_pick_play(&q, 1, 1, ICO_BENCH_FX_AURA, f++);
    }
    CHECK(got == ICO_BENCH_PLAY3, "the motion blur off: armed without it (%d)", got);
    /* another kind armed first */
    IcoBenchPick r;
    ico_bench_pick_init(&r);
    r.armed = ICO_BENCH_ROOM3;
    for (uint32_t i = 0; i <= ICO_BENCH_PLAY_SETTLE; i++) {
        got = ico_bench_pick_play(&r, 1, 1, ICO_BENCH_FX_ALL, f++);
    }
    CHECK(got == -1 && r.armed == ICO_BENCH_ROOM3, "the room's scene arm first (%d)", got);
    CHECK(!ico_bench_kind_is_scene(ICO_BENCH_PLAY3), "not a scene kind");
    CHECK(strcmp(ico_bench_kind_name(ICO_BENCH_PLAY3),
                 "the first room in play (stage 3, the player in control; the motion blur where "
                 "its switch is on)") == 0,
          "the kind's name");
    CHECK(ICO_BENCH_FRAMES >= ICO_BENCH_KINDS, "every kind fits a run (%d of %d)", ICO_BENCH_FRAMES,
          ICO_BENCH_KINDS);
    /* the remote's title screen: named, never a scene kind the bench picks */
    CHECK(!ico_bench_kind_is_scene(ICO_BENCH_TITLE) &&
              strcmp(ico_bench_kind_name(ICO_BENCH_TITLE), "the title screen (its fog)") == 0,
          "the title kind");
}

/* the arm's follow (ico_bench_pick_follow): an armed frame the ring let go
   moves to the newest held frame when that is later; never with none held,
   an older or the same newest, no arm, or the paused picture's arm; the
   run's order puts the effects' frame first and keeps the rest as kept */
static void testFollow(void)
{
    IcoBenchPick p;
    ico_bench_pick_init(&p);
    CHECK(ico_bench_pick_follow(&p, 50u, 1) == 0 && p.followed == 0, "no arm: nothing");
    p.armed = ICO_BENCH_ROOM3;
    p.armedFrame = 40u;
    CHECK(ico_bench_pick_follow(&p, 50u, 0) == 0 && p.armedFrame == 40u, "none held");
    CHECK(ico_bench_pick_follow(&p, 40u, 1) == 0 && p.armedFrame == 40u, "the same frame");
    CHECK(ico_bench_pick_follow(&p, 39u, 1) == 0 && p.armedFrame == 40u, "an older one");
    CHECK(ico_bench_pick_follow(&p, 45u, 1) == 1 && p.armedFrame == 45u && p.followed == 1,
          "moved to the newest");
    p.armed = ICO_BENCH_LAMPS_PLAIN;
    CHECK(ico_bench_pick_follow(&p, 47u, 1) == 1 && p.armedFrame == 47u && p.followed == 2,
          "an opening kind follows too");
    p.armed = ICO_BENCH_EFFECTS;
    CHECK(ico_bench_pick_follow(&p, 49u, 1) == 1 && p.armedFrame == 49u, "the effects' kind");
    p.armed = ICO_BENCH_PAUSE;
    CHECK(ico_bench_pick_follow(&p, 60u, 1) == 0 && p.armedFrame == 49u, "never the pause's");
    const int kinds[4] = {ICO_BENCH_BOAT, ICO_BENCH_ROOM3, ICO_BENCH_EFFECTS, ICO_BENCH_PAUSE};
    int order[4] = {-1, -1, -1, -1};
    ico_bench_run_order(kinds, 4, order);
    CHECK(order[0] == 2 && order[1] == 0 && order[2] == 1 && order[3] == 3,
          "the effects first, the rest as kept (%d %d %d %d)", order[0], order[1], order[2],
          order[3]);
    /* the first room in play before the effects' frame, wherever it was kept */
    const int k5[5] = {ICO_BENCH_BOAT, ICO_BENCH_EFFECTS, ICO_BENCH_HALL43, ICO_BENCH_PLAY3,
                       ICO_BENCH_PAUSE};
    int o5[5] = {-1, -1, -1, -1, -1};
    ico_bench_run_order(k5, 5, o5);
    CHECK(o5[0] == 3 && o5[1] == 1 && o5[2] == 0 && o5[3] == 2 && o5[4] == 4,
          "the first room in play first, then the effects, the rest as kept (%d %d %d %d %d)",
          o5[0], o5[1], o5[2], o5[3], o5[4]);
    /* then the deja vu scene, then the opening's lamps pictures, then the
       rest as kept */
    const int k6[6] = {ICO_BENCH_DARK,         ICO_BENCH_LAMPS_PLAIN, ICO_BENCH_DEJA,
                       ICO_BENCH_LAMPS_VOLUME, ICO_BENCH_PAUSE,       ICO_BENCH_EFFECTS};
    int o6[6] = {-1, -1, -1, -1, -1, -1};
    ico_bench_run_order(k6, 6, o6);
    CHECK(o6[0] == 5 && o6[1] == 2 && o6[2] == 1 && o6[3] == 3 && o6[4] == 0 && o6[5] == 4,
          "the effects, the deja vu scene, the lamps, the rest as kept (%d %d %d %d %d %d)", o6[0],
          o6[1], o6[2], o6[3], o6[4], o6[5]);
    const int none[2] = {ICO_BENCH_PAUSE, ICO_BENCH_DARK};
    int o2[2] = {-1, -1};
    ico_bench_run_order(none, 2, o2);
    CHECK(o2[0] == 0 && o2[1] == 1, "no effects' frame: as kept");
}

static void testPic(void)
{
    /* the hash: FNV-1a 64 of "a" is af63dc4c8601ec8c */
    const uint8_t a1[1] = {'a'};
    CHECK(ico_bench_pic_hash(a1, 1) == 0xaf63dc4c8601ec8cull, "fnv of a");
    CHECK(ico_bench_pic_hash(NULL, 0) == 14695981039346656037ull, "fnv of nothing");
    /* two 4x3 pictures differing in the pixels (1,1) and (3,2) */
    uint8_t pa[4 * 3 * 4], pb[4 * 3 * 4];
    memset(pa, 7, sizeof(pa));
    memcpy(pb, pa, sizeof(pb));
    pb[(1 * 4 + 1) * 4 + 2] = 9;
    pb[(2 * 4 + 3) * 4 + 0] = 0;
    IcoBenchPicDiff d;
    ico_bench_pic_diff(pa, pb, 4, 3, &d);
    CHECK(d.pixels == 2 && d.x0 == 1 && d.y0 == 1 && d.x1 == 4 && d.y1 == 3,
          "box 1,1-4,3 of 2 (%u,%u-%u,%u, %llu)", d.x0, d.y0, d.x1, d.y1,
          (unsigned long long)d.pixels);
    ico_bench_pic_diff(pa, pa, 4, 3, &d);
    CHECK(d.pixels == 0 && d.x1 == 0, "the same: nothing");
    /* the rounds: 9 s over 1 s rounds is 9; over 4 s, 2 kept to 4; over 0.1
       s, 90 kept to 24 */
    CHECK(ico_bench_pic_rounds(1000.0, 9000.0, 4, 24) == 9, "9 rounds");
    CHECK(ico_bench_pic_rounds(4000.0, 9000.0, 4, 24) == 4, "at least 4");
    CHECK(ico_bench_pic_rounds(100.0, 9000.0, 4, 24) == 24, "at most 24");
    CHECK(ico_bench_pic_rounds(0.0, 9000.0, 4, 24) == 24, "no time: most");
    /* an intermittent difference: repeats 1 and 3 the same, 2 and 4 not */
    IcoBenchPicTally t;
    memset(&t, 0, sizeof(t));
    t.exact = 1;
    IcoBenchPicDiff big = {10, 20, 30, 40, 400}, small = {0, 0, 1, 1, 1};
    ico_bench_pic_note(&t, 1, 1, NULL);
    ico_bench_pic_note(&t, 2, 0, &small);
    ico_bench_pic_note(&t, 3, 1, NULL);
    ico_bench_pic_note(&t, 4, 0, &big);
    CHECK(t.compared == 4 && t.differing == 2 && t.firstRepeat == 2 && t.first.pixels == 1 &&
              t.mostPixels == 400,
          "the tally (%d %d %d)", t.compared, t.differing, t.firstRepeat);
    char line[1024];
    ico_bench_pic_check_line(line, sizeof(line), 3, 9, 4, 2364, 1080, 0x1234ull, NULL);
    CHECK(strcmp(line, "bench: frame 3: the picture check: 9 rounds of the baseline and 4 exact "
                       "variants, each picture the DISPLAY target 2364x1080 read back after a "
                       "warm-up replay; the reference hash 0000000000001234") == 0,
          "check line: %s", line);
    ico_bench_pic_check_line(line, sizeof(line), 3, 0, 0, 0, 0, 0, "no exact candidate");
    CHECK(strcmp(line, "bench: frame 3: the picture check not run: no exact candidate") == 0,
          "not run: %s", line);
    /* the verdict over made-up results: the baseline 20 ms (19.5-20.5), the
       variant 18.9 ms with both rounds below: outside; GPU inside */
    static IcoBenchRun run;
    memset(&run, 0, sizeof(run));
    run.frame = 3;
    run.nVariants = 3;
    snprintf(run.info[0].name, sizeof(run.info[0].name), "baseline");
    snprintf(run.info[1].name, sizeof(run.info[1].name), "the occlusion test on");
    run.info[1].exact = 1;
    snprintf(run.info[2].name, sizeof(run.info[2].name), "the crack fill off");
    run.info[2].priced = 1;
    IcoBenchResult res[3];
    memset(res, 0, sizeof(res));
    res[0].ran = res[1].ran = res[2].ran = 10;
    res[0].pic = (IcoBenchStat){20.0, 19.5, 20.5, 10};
    res[0].gpu = (IcoBenchStat){15.0, 14.0, 16.0, 10};
    res[1].pic = (IcoBenchStat){18.9, 18.7, 19.1, 10};
    res[1].gpu = (IcoBenchStat){15.5, 15.0, 16.0, 10};
    res[1].delta = -1.1;
    res[1].deltaLo = -1.3;
    res[1].deltaHi = -0.9;
    res[1].deltaRounds = 2;
    res[2].pic = (IcoBenchStat){19.8, 19.0, 20.6, 10};
    res[2].delta = -0.2;
    res[2].deltaLo = -0.6;
    res[2].deltaHi = 0.2;
    res[2].deltaRounds = 2;
    CHECK(ico_bench_pic_outside(&res[0], &res[1]) && !ico_bench_pic_outside(&res[0], &res[2]),
          "outside / inside");
    ico_bench_pic_verdict_line(line, sizeof(line), &run, 1, res, &t);
    CHECK(strcmp(line, "bench: frame 3 | the occlusion test on | candidate: picture 18.90 ms "
                       "against the baseline's 20.00 ms (its quartiles 19.50-20.50; -1.10 ms: "
                       "outside them, every round the same sign), GPU 15.50 ms against 15.00 ms "
                       "(14.00-16.00; inside) | pictures compared 4, differing 2 (first at repeat "
                       "2, box 0,0-1,1, 1 pixels; most 400 pixels)") == 0,
          "verdict: %s", line);
    IcoBenchPicTally none;
    memset(&none, 0, sizeof(none));
    ico_bench_pic_verdict_line(line, sizeof(line), &run, 2, res, &none);
    CHECK(strcmp(line, "bench: frame 3 | the crack fill off | candidate: picture 19.80 ms against "
                       "the baseline's 20.00 ms (its quartiles 19.50-20.50; -0.20 ms: inside "
                       "them), GPU no stamps | pictures not compared (it changes the picture by "
                       "design)") == 0,
          "priced: %s", line);
    IcoBenchPicTally self;
    memset(&self, 0, sizeof(self));
    self.exact = 1;
    ico_bench_pic_note(&self, 1, 1, NULL);
    ico_bench_pic_verdict_line(line, sizeof(line), &run, 0, res, &self);
    CHECK(strcmp(line, "bench: frame 3 | baseline | the baseline against itself: compared 1, "
                       "differing 0") == 0,
          "self: %s", line);
}

/* the lamp frames' undoings' lines (ico_bench_undo_line): what each made
   again, placed or held, and nothing for any other variant */
static void testUndo(void)
{
    char line[1024];
    IcoBenchUndo u;
    memset(&u, 0, sizeof(u));
    CHECK(ico_bench_undo_line(line, sizeof(line), 1, "baseline", &u) == 0 && line[0] == '\0',
          "none: %s", line);
    u.kind = ICO_BENCH_UNDO_PIPES;
    u.made = 23;
    u.noCache = 23;
    u.ms = 812.4;
    u.longestMs = 120.3;
    u.binds = 410;
    u.turned = 398;
    u.notCached = 12;
    ico_bench_undo_line(line, sizeof(line), 1,
                        "the frame's pipelines made again without the driver's cache", &u);
    CHECK(strcmp(line, "bench: frame 1 | the frame's pipelines made again without the driver's "
                       "cache | made again: 23 pipelines (without the driver's cache asked: 0 made "
                       "through it, 23 without it; 0 failed, 0 keys past the bound) in 812.4 ms "
                       "on the drawing thread (the longest 120.3 ms); binds 410: 398 to a "
                       "pipeline made again, 12 as they were (12 not the cache's pipeline for "
                       "their key)") == 0,
          "pipes: %s", line);
    u.cacheAsked = 1;
    u.viaCache = 23;
    u.noCache = 0;
    ico_bench_undo_line(line, sizeof(line), 1, "cached", &u);
    CHECK(strstr(line, "(through the driver's cache asked: 23 made through it, 0 without it;") !=
              NULL,
          "cached: %s", line);
    memset(&u, 0, sizeof(u));
    u.kind = ICO_BENCH_UNDO_PIPES;
    u.made = 6;
    u.noCache = 6;
    u.ms = 600.0;
    u.longestMs = 150.0;
    u.binds = 410;
    u.turned = 30;
    u.notCached = 12;
    u.outside = 368;
    u.lampsKeys = 6;
    ico_bench_undo_line(line, sizeof(line), 2, "lamps", &u);
    CHECK(strcmp(line, "bench: frame 2 | lamps | made again: 6 pipelines (without the driver's "
                       "cache asked: 0 made through it, 6 without it; 0 failed, 0 keys past the "
                       "bound) in 600.0 ms on the drawing thread (the longest 150.0 ms); binds "
                       "410: 30 to a pipeline made again, 380 as they were (12 not the cache's "
                       "pipeline for their key, 368 outside the lamps' 6 keys)") == 0,
          "lamps: %s", line);
    memset(&u, 0, sizeof(u));
    u.kind = ICO_BENCH_UNDO_ARENA;
    u.meshes = 120;
    u.retiredFreed = 4;
    u.retiredBytes = 8192;
    u.placedKnown = 1;
    u.moved = 3;
    u.chunkMoved = 1;
    u.back = 120;
    ico_bench_undo_line(line, sizeof(line), 2, "arena", &u);
    CHECK(strcmp(line, "bench: frame 2 | arena | placed by the old arena's rule: 120 meshes "
                       "(every retired span free at once first: 4 spans, 8 KB), 3 in another "
                       "place than the fix had them (1 in another chunk); put back where they "
                       "were after it 120, not 0; written again in its blocks 0 meshes, 0 in "
                       "place") == 0,
          "arena: %s", line);
    u.placedKnown = 0;
    ico_bench_undo_line(line, sizeof(line), 2, "arena", &u);
    CHECK(strstr(line, "8 KB), not known yet: 3 in another place") != NULL, "arena unknown: %s",
          line);
    memset(&u, 0, sizeof(u));
    u.kind = ICO_BENCH_UNDO_HELD;
    u.heldAsked = u.heldWritten = 80384u * 1024u;
    ico_bench_undo_line(line, sizeof(line), 1, "held", &u);
    CHECK(strcmp(line, "bench: frame 1 | held | held once more: 80384 KB written of 80384 KB "
                       "asked (the bytes the live check holds)") == 0,
          "held: %s", line);
}

/* the live picture check's pure parts (bench_live.h): the spacing, the
   in-flight words and the verdict lines, word for word */
static void testLive(void)
{
    /* not in a stage's first second; every 3 s in its first 10; every 30 s
       after; the bounds */
    CHECK(!ico_live_due(500.0, -1.0, 0), "in the stage's first second");
    CHECK(ico_live_due(1500.0, -1.0, 0), "the stage's first arm");
    CHECK(!ico_live_due(4000.0, 2500.0, 1), "2.5 s after an arm, early");
    CHECK(ico_live_due(4500.0, 3000.0, 1), "3 s after an arm, early");
    CHECK(!ico_live_due(20000.0, 3000.0, 1), "3 s after an arm, late");
    CHECK(ico_live_due(40000.0, 30000.0, 1), "30 s after an arm, late");
    CHECK(!ico_live_due(40000.0, 30000.0, ICO_LIVE_PER_STAGE), "the stage's bound");
    /* a cutscene: not in its first second, then every 2 s, its own bound */
    CHECK(!ico_live_due_scene(500.0, -1.0, 0), "in the cutscene's first second");
    CHECK(ico_live_due_scene(1500.0, -1.0, 0), "the cutscene's first arm");
    CHECK(!ico_live_due_scene(20000.0, 1900.0, 1), "1.9 s after an arm in a cutscene");
    CHECK(ico_live_due_scene(20000.0, 2000.0, 1), "2 s after an arm in a cutscene");
    CHECK(!ico_live_due_scene(20000.0, 2000.0, ICO_LIVE_PER_SCENE), "the cutscene's bound");
    char line[1024];
    IcoLiveFlight f;
    memset(&f, 0, sizeof(f));
    f.known = 1;
    f.beforeAtRecord = 2;
    f.beforeAtSubmit = 2;
    f.writes[0] = 3;
    f.over[0] = 3;
    f.bytes[0] = 48u * 1024u;
    f.gapMs[0] = 2.1;
    f.gapMs[1] = -1.0;
    f.writes[2] = 1;
    f.gapMs[2] = -1.0;
    f.uploadKB = 1200;
    (void)ico_live_flight_text(line, sizeof(line), &f);
    CHECK(strcmp(line, "the picture before running on the GPU at its record and running on the GPU "
                       "at its hand-over; uploads 1200 KB (mesh ranges again 3, 48 KB, over a "
                       "running reader, its end 2.10 ms after the write's submission; textures in "
                       "place 0; the VU record written); the barrier scopes narrow") == 0,
          "the flight text: %s", line);
    f.known = 0;
    f.wideScopes = 1;
    (void)ico_live_flight_text(line, sizeof(line), &f);
    CHECK(strcmp(line, "the gap figures not known (its replay was not followed any more); uploads "
                       "1200 KB; the barrier scopes wide") == 0,
          "the flight text, not known: %s", line);
    IcoBenchPicDiff d = {100, 200, 116, 216, 256};
    (void)ico_live_verdict_line(line, sizeof(line), 1, 3, 1234, 43, 5678, 2364, 1080,
                                ICO_LIVE_DIFFERS, &d, 2364, 1080, "x");
    CHECK(strcmp(line, "bench: live 1 of 3: frame 1234 (stage 43, replay 5678, 2364x1080): differs "
                       "from its quiet redraw: box 100,200-116,216, 256 pixels; in flight: x") == 0,
          "the verdict, differing: %s", line);
    (void)ico_live_verdict_line(line, sizeof(line), 2, 3, 9, -1, 7, 640, 480, ICO_LIVE_SAME, NULL,
                                640, 480, "y");
    CHECK(strcmp(line, "bench: live 2 of 3: frame 9 (replay 7, 640x480): the same bytes as its "
                       "quiet redraw; in flight: y") == 0,
          "the verdict, the same: %s", line);
    (void)ico_live_verdict_line(line, sizeof(line), 3, 3, 9, 3, 7, 640, 480, ICO_LIVE_CARRIED, NULL,
                                640, 480, NULL);
    CHECK(strcmp(line, "bench: live 3 of 3: frame 9 (stage 3, replay 7, 640x480): not compared: "
                       "its picture depends on the picture before (its first quiet redraw after "
                       "another frame differs from the next: a feedback effect or a target "
                       "carried from the picture before); in flight: not known") == 0,
          "the verdict, carried: %s", line);
    (void)ico_live_verdict_line(line, sizeof(line), 2, 16, 5036, 40, 14058, 2364, 1080,
                                ICO_LIVE_FROM_HELD, NULL, 2364, 1080, "z");
    CHECK(strcmp(line, "bench: live 2 of 16: frame 5036 (stage 40, replay 14058, 2364x1080): not "
                       "compared: it starts from a target its tick's first picture held for it "
                       "(the aura's feedback, the motion blur's old frame or the held glow), whose "
                       "bytes its dump does not carry: its quiet redraws read whatever that "
                       "target holds now; in flight: z") == 0,
          "the verdict, from a held target: %s", line);
}

/* ------------------------------------------------ the live check's kept set */

/* a picture of a made-up run: its stage, cutscene, mesh ranges written
   again and of them over a running reader */
typedef struct LivePicIn {
    int stage, scene;
    unsigned again, over;
} LivePicIn;

typedef int (*LivePlaceFn)(const IcoLiveSlot *slots, int cap, int room, const IcoLiveSlot *cand,
                           int *how);

/* a mutation: the rule the PowerVR phone's log showed (a free place, else
   none: the first pictures fill the set and later stages get nothing) */
static int placeFirstOnly(const IcoLiveSlot *slots, int cap, int room, const IcoLiveSlot *cand,
                          int *how)
{
    (void)cand;
    *how = ICO_LIVE_PLACE_NONE;
    for (int i = 0; room && i < cap; i++) {
        if (!slots[i].used) {
            *how = ICO_LIVE_PLACE_FREE;
            return i;
        }
    }
    return -1;
}

/* a mutation: the rule, but when each stage holds one, the newest stage's
   gives way (the newest stages starved by the earlier ones) */
static int placeNewestOut(const IcoLiveSlot *slots, int cap, int room, const IcoLiveSlot *cand,
                          int *how)
{
    int at = ico_live_place(slots, cap, room, cand, how);
    if (at >= 0 && *how == ICO_LIVE_PLACE_STAGE &&
        ico_live_count(slots, cap, slots[at].stage) == 1) {
        for (int i = 0; i < cap; i++) {
            if (slots[i].used && slots[i].seq > slots[at].seq) {
                at = i;
            }
        }
    }
    return at;
}

/* the made-up run through place into cap slots (cap at most ICO_LIVE_HELD) */
static void livePlay(LivePlaceFn place, const LivePicIn *in, int n, int cap, IcoLiveSlot *slots)
{
    int used = 0;
    memset(slots, 0, sizeof(IcoLiveSlot) * (size_t)cap);
    for (int i = 0; i < n; i++) {
        IcoLiveSlot c;
        memset(&c, 0, sizeof(c));
        c.used = 1;
        c.stage = in[i].stage;
        c.scene = in[i].scene;
        c.again = in[i].again;
        c.againOver = in[i].over;
        c.seq = (uint32_t)i + 1u;
        int how = 0;
        const int at = place(slots, cap, used < cap, &c, &how);
        if (at < 0) {
            continue;
        }
        used += !slots[at].used;
        slots[at] = c;
    }
}

/* whether the kept set covers the run: the newest cap stages seen (every
   stage when there are no more than cap) each hold a picture, the newest
   stage among them; *missing the first stage that does not (-1 none) */
static int liveCovers(const LivePicIn *in, int n, int cap, const IcoLiveSlot *slots, int *missing)
{
    int order[64], k = 0; /* the stages by their last picture, newest first */
    *missing = -1;
    for (int i = n - 1; i >= 0 && k < 64; i--) {
        int seen = 0;
        for (int j = 0; j < k && !seen; j++) {
            seen = order[j] == in[i].stage;
        }
        if (!seen) {
            order[k++] = in[i].stage;
        }
    }
    for (int j = 0; j < k && j < cap; j++) {
        if (ico_live_count(slots, cap, order[j]) == 0) {
            *missing = order[j];
            return 0;
        }
    }
    return 1;
}

/* the kept slot of stage with the highest rank (-1 none) */
static int liveBestRank(const IcoLiveSlot *slots, int cap, int stage)
{
    int best = -1;
    for (int i = 0; i < cap; i++) {
        if (slots[i].used && slots[i].stage == stage && ico_live_rank(&slots[i]) > best) {
            best = ico_live_rank(&slots[i]);
        }
    }
    return best;
}

/* The kept set over made-up runs of more pictures and stages than places
   (bench_live.h's head comment): every stage, or the newest when there are
   more stages than places, holds a picture, the newest stage always; within
   a stage the pictures with a mesh range written again and the cutscene's
   kept; the two mutations above fail the same checks. */
static void testLiveSpread(void)
{
    IcoLiveSlot slots[ICO_LIVE_HELD];
    int missing = -1;
    /* the PowerVR phone's run (stages 1, 41, 42, 43, 40, 3; 43 the
       cutscene where triangles vanished) into its 6 places */
    static const LivePicIn owner[] = {
        {1, 0, 0, 0},  {1, 1, 0, 0},  {1, 1, 0, 0},  {41, 0, 0, 0}, {41, 1, 0, 0},
        {41, 1, 0, 0}, {41, 1, 0, 0}, {42, 0, 0, 0}, {43, 1, 0, 0}, {43, 1, 6, 6},
        {43, 1, 0, 0}, {40, 0, 0, 0}, {40, 0, 2, 0}, {3, 0, 0, 0},
    };
    const int nOwner = (int)(sizeof(owner) / sizeof(owner[0]));
    livePlay(ico_live_place, owner, nOwner, 6, slots);
    CHECK(liveCovers(owner, nOwner, 6, slots, &missing), "the owner's run: stage %d holds none",
          missing);
    CHECK(liveBestRank(slots, 6, 43) == 7,
          "the cutscene 43's picture with mesh ranges written again over a running reader kept "
          "(rank %d)",
          liveBestRank(slots, 6, 43));
    CHECK(liveBestRank(slots, 6, 40) == 2, "stage 40's picture with a mesh range again kept");
    livePlay(placeFirstOnly, owner, nOwner, 6, slots);
    CHECK(!liveCovers(owner, nOwner, 6, slots, &missing) && missing == 3,
          "the first-only mutation must leave the newest stage 3 out (missing %d)", missing);
    /* the same run into the real bound: every picture's stage held */
    livePlay(ico_live_place, owner, nOwner, ICO_LIVE_HELD, slots);
    CHECK(liveCovers(owner, nOwner, ICO_LIVE_HELD, slots, &missing),
          "the owner's run in %d places: stage %d holds none", ICO_LIVE_HELD, missing);

    /* more stages than places: ICO_LIVE_HELD + 4 stages, two pictures each */
    LivePicIn many[2 * (ICO_LIVE_HELD + 4)];
    const int nMany = (int)(sizeof(many) / sizeof(many[0]));
    for (int i = 0; i < nMany; i++) {
        many[i].stage = 100 + i / 2;
        many[i].scene = i % 2;
        many[i].again = 0;
        many[i].over = 0;
    }
    livePlay(ico_live_place, many, nMany, ICO_LIVE_HELD, slots);
    CHECK(liveCovers(many, nMany, ICO_LIVE_HELD, slots, &missing),
          "more stages than places: stage %d of the newest holds none", missing);
    CHECK(ico_live_count(slots, ICO_LIVE_HELD, 100 + ICO_LIVE_HELD + 3) == 1,
          "the newest stage holds a picture");
    CHECK(ico_live_count(slots, ICO_LIVE_HELD, 100) == 0, "the oldest stage gave way");
    livePlay(placeFirstOnly, many, nMany, ICO_LIVE_HELD, slots);
    CHECK(!liveCovers(many, nMany, ICO_LIVE_HELD, slots, &missing),
          "the first-only mutation must fail more stages than places");
    livePlay(placeNewestOut, many, nMany, ICO_LIVE_HELD, slots);
    CHECK(!liveCovers(many, nMany, ICO_LIVE_HELD, slots, &missing),
          "the newest-out mutation must fail more stages than places");

    /* a stage's share: 4 places, stage 1 four pictures, then stage 2 three */
    static const LivePicIn share[] = {{1, 0, 0, 0}, {1, 0, 0, 0}, {1, 0, 0, 0}, {1, 0, 0, 0},
                                      {2, 0, 0, 0}, {2, 0, 0, 0}, {2, 0, 0, 0}};
    livePlay(ico_live_place, share, 7, 4, slots);
    CHECK(ico_live_count(slots, 4, 1) == 2 && ico_live_count(slots, 4, 2) == 2,
          "the share: stage 1 %d, stage 2 %d", ico_live_count(slots, 4, 1),
          ico_live_count(slots, 4, 2));
    /* within a stage: 2 places, two plain, a cutscene's, one with a mesh
       range written again, one plain after them */
    static const LivePicIn rank[] = {
        {5, 0, 0, 0}, {5, 0, 0, 0}, {5, 1, 0, 0}, {5, 0, 3, 0}, {5, 0, 0, 0}};
    livePlay(ico_live_place, rank, 5, 2, slots);
    CHECK(ico_live_rank(&slots[0]) + ico_live_rank(&slots[1]) == 3,
          "within a stage the cutscene's (1) and the one written again (2) kept: ranks %d, %d",
          ico_live_rank(&slots[0]), ico_live_rank(&slots[1]));

    /* the run's order: each stage's best first, the newest stage first */
    IcoLiveSlot o[5];
    memset(o, 0, sizeof(o));
    const int st[5] = {1, 1, 2, 3, 2}, sc[5] = {0, 1, 0, 0, 0};
    const unsigned ag[5] = {0, 0, 0, 1, 1}, ov[5] = {0, 0, 0, 0, 1};
    for (int i = 0; i < 5; i++) {
        o[i].used = 1;
        o[i].stage = st[i];
        o[i].scene = sc[i];
        o[i].again = ag[i];
        o[i].againOver = ov[i];
        o[i].seq = (uint32_t)i + 1u;
    }
    int ord[5];
    const int no = ico_live_order(o, 5, ord);
    CHECK(no == 5 && ord[0] == 4 && ord[1] == 3 && ord[2] == 1 && ord[3] == 2 && ord[4] == 0,
          "the order: %d %d %d %d %d", ord[0], ord[1], ord[2], ord[3], ord[4]);

    /* the end line's part, word for word */
    IcoLiveCover cv;
    ico_live_cover_reset(&cv);
    const int seen[6] = {1, 2, 41, 42, 43, 44};
    for (int i = 0; i < 6; i++) {
        (void)ico_live_cover_seen(&cv, seen[i]);
    }
    CHECK(ico_live_cover_seen(&cv, 41) == 2 && cv.n == 6, "a stage seen again is seen once");
    ico_live_cover_lost(&cv, 2, ICO_LIVE_LOST_GAVE_WAY);
    const int ran[4] = {43, 41, 1, 42};
    char line[1024];
    (void)ico_live_cover_text(line, sizeof(line), &cv, ran, 4, 3, 16,
                              "stopped at the bench's time cap");
    CHECK(strcmp(line, "; stages with a picture checked: 43, 41, 1; seen with none: 2 (its "
                       "picture gave way to a later stage's: more stages than the 16 places), 42 "
                       "(its pictures not reached before the check's end: stopped at the bench's "
                       "time cap), 44 (no picture taken there: under 1 s of play in it, or none "
                       "could be armed)") == 0,
          "the cover text: %s", line);
    (void)ico_live_cover_text(line, sizeof(line), &cv, ran, 4, 4, 16, "done");
    CHECK(strcmp(line, "; stages with a picture checked: 43, 41, 1, 42; seen with none: 2 (its "
                       "picture gave way to a later stage's: more stages than the 16 places), 44 "
                       "(no picture taken there: under 1 s of play in it, or none could be "
                       "armed)") == 0,
          "the cover text, every picture checked: %s", line);
    ico_live_cover_reset(&cv);
    (void)ico_live_cover_seen(&cv, 7);
    const int one[1] = {7};
    (void)ico_live_cover_text(line, sizeof(line), &cv, one, 1, 1, ICO_LIVE_HELD, "done");
    CHECK(strcmp(line, "; stages with a picture checked: 7; seen with none: none") == 0,
          "the cover text, all covered: %s", line);
}

/* the flicker watch's pictures in the kept set (rank 8), its verdict line,
   the end line's part and the let-go reason */
static void testLiveFlick(void)
{
    IcoLiveSlot s;
    memset(&s, 0, sizeof(s));
    s.used = 1;
    s.flick = 5;
    CHECK(ico_live_rank(&s) == 8, "a flicker jump's picture ranks 8 (%d)", ico_live_rank(&s));
    s.againOver = 1;
    s.again = 1;
    s.scene = 1;
    CHECK(ico_live_rank(&s) == 15, "with every other mark 15 (%d)", ico_live_rank(&s));
    /* a full set, every stage holding two of the highest rank without the
       watch (7): a jump's picture of a stage takes its lowest's place */
    IcoLiveSlot slots[ICO_LIVE_HELD];
    memset(slots, 0, sizeof(slots));
    for (int i = 0; i < ICO_LIVE_HELD; i++) {
        slots[i].used = 1;
        slots[i].stage = 1 + i / 2;
        slots[i].again = slots[i].againOver = 1;
        slots[i].scene = 1;
        slots[i].seq = (uint32_t)i + 1u;
    }
    IcoLiveSlot cand;
    memset(&cand, 0, sizeof(cand));
    cand.used = 1;
    cand.stage = 3;
    cand.again = cand.againOver = 1;
    cand.scene = 1;
    cand.seq = 99;
    int how = -1;
    int at = ico_live_place(slots, ICO_LIVE_HELD, 0, &cand, &how);
    CHECK(at < 0 && how == ICO_LIVE_PLACE_NONE, "rank 7 against rank 7: not kept (%d, %d)", at,
          how);
    cand.flick = 9;
    at = ico_live_place(slots, ICO_LIVE_HELD, 0, &cand, &how);
    CHECK(at >= 0 && slots[at].stage == 3 && how == ICO_LIVE_PLACE_BETTER,
          "a jump's picture takes its stage's lowest place (%d, %d)", at, how);
    char line[1024];
    ico_live_flick_verdict_line(line, sizeof(line), 1, "event 1: E", ICO_LIVE_SAME, NULL,
                                ICO_LIVE_NATIVE_FOUND, "list 0 command 636");
    CHECK(strcmp(line, "bench: live 1 | flicker event: event 1: E; its picture against its quiet "
                       "redraw: the same bytes (the frame draws it so); the native draw against "
                       "the reference path: OUTSIDE the gate in its quiet redraw too: the "
                       "command: list 0 command 636") == 0,
          "the verdict line, a command: %s", line);
    const IcoBenchPicDiff d = {10, 20, 30, 40, 99};
    ico_live_flick_verdict_line(line, sizeof(line), 2, "event 2: E", ICO_LIVE_DIFFERS, &d,
                                ICO_LIVE_NATIVE_LIVE_ONLY, "");
    CHECK(strcmp(line, "bench: live 2 | flicker event: event 2: E; its picture against its quiet "
                       "redraw: differs: box 10,20-30,40, 99 pixels (play's timing drew it); the "
                       "native draw against the reference path: OUTSIDE the gate in the live "
                       "picture alone (its quiet redraw holds it: the difference needs play's "
                       "timing)") == 0,
          "the verdict line, play's timing: %s", line);
    ico_live_flick_verdict_line(line, sizeof(line), 3, "event 3: E", ICO_LIVE_CARRIED, NULL,
                                ICO_LIVE_NATIVE_QUIET, "2 commands");
    CHECK(strcmp(line, "bench: live 3 | flicker event: event 3: E; its picture against its quiet "
                       "redraw: not compared (it depends on the picture before); the native draw "
                       "against the reference path: OUTSIDE the gate in its quiet redraw too, no "
                       "single command found (2 commands)") == 0,
          "the verdict line, no single command: %s", line);
    ico_live_flick_done_text(line, sizeof(line), 3, 2, 2);
    CHECK(strcmp(line, "; flicker events: 3 seen in play, 2 with a picture kept, 2 with a "
                       "verdict") == 0,
          "the end line's part: %s", line);
    IcoLiveCover cv;
    ico_live_cover_reset(&cv);
    ico_live_cover_lost(&cv, 9, ICO_LIVE_LOST_LET_GO);
    (void)ico_live_cover_text(line, sizeof(line), &cv, NULL, 0, 0, ICO_LIVE_HELD, "done");
    CHECK(strcmp(line, "; stages with a picture checked: none; seen with none: 9 (its picture, "
                       "taken for a flicker jump, was let go (the jump did not return, or the "
                       "picture came after its return))") == 0,
          "the let-go reason: %s", line);
}

static void testOffWord(void);

int main(void)
{
    testLive();
    testLiveSpread();
    testLiveFlick();
    testStagePick();
    testEffectsPick();
    testFollow();
    testPlayPick();
    testPic();
    testSkip();
    testPick();
    testSchedule();
    testK();
    testQuantiles();
    testResults();
    testPairs();
    testRows();
    testFloor();
    testUndo();
    testOffWord();
    if (fails) {
        printf("bench_plan_test: %d failures\n", fails);
        return 1;
    }
    printf("bench_plan_test: ok\n");
    return 0;
}

/* ICO_RD_BENCH_OFF's word (ico_bench_off_word): 1 and on keep the bench
   from starting by itself, unset, empty, 0 and off leave it as the build
   has it, anything else is not a word of it */
static void testOffWord(void)
{
    CHECK(ico_bench_off_word(NULL) == 0, "unset: %d", ico_bench_off_word(NULL));
    CHECK(ico_bench_off_word("") == 0, "empty: %d", ico_bench_off_word(""));
    CHECK(ico_bench_off_word("0") == 0, "0: %d", ico_bench_off_word("0"));
    CHECK(ico_bench_off_word("off") == 0, "off: %d", ico_bench_off_word("off"));
    CHECK(ico_bench_off_word("1") == 1, "1: %d", ico_bench_off_word("1"));
    CHECK(ico_bench_off_word("on") == 1, "on: %d", ico_bench_off_word("on"));
    CHECK(ico_bench_off_word("yes") == -1, "yes: %d", ico_bench_off_word("yes"));
    CHECK(ico_bench_off_word("10") == -1, "10: %d", ico_bench_off_word("10"));
}
