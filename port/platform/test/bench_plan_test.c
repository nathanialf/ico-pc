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
 * verdict lines).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "bench_live.h"
#include "bench_pic.h"
#include "bench_plan.h"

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
    /* the window's: 48 variants, 3 rounds fit the block bound */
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
                       "crack fills 1, SCENE presented 0") == 0,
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
                       "0,1") == 0,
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
    CHECK(ico_bench_stage_kind(42, 42, 43, 45, 3) == ICO_BENCH_BOAT &&
              ico_bench_stage_kind(45, 42, 43, 45, 3) == ICO_BENCH_HALL45 &&
              ico_bench_stage_kind(3, 42, 43, 45, 3) == ICO_BENCH_ROOM3 &&
              ico_bench_stage_kind(7, 42, 43, 45, 3) == -1 &&
              ico_bench_stage_kind(-1, -1, 43, 45, 3) == -1,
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
    CHECK(ico_bench_kind_is_scene(ICO_BENCH_BOAT) && !ico_bench_kind_is_scene(ICO_BENCH_PAUSE) &&
              !ico_bench_kind_is_scene(-1),
          "scene kinds");
    CHECK(strcmp(ico_bench_kind_name(ICO_BENCH_ROOM3), "the first room (stage 3)") == 0,
          "room name");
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

/* the live picture check's pure parts (bench_live.h): the spacing, the
   in-flight words and the verdict lines, word for word */
static void testLive(void)
{
    /* not in a stage's first second; every 3 s in its first 10; every 30 s
       after; the bounds */
    CHECK(!ico_live_due(500.0, -1.0, 0, 0), "in the stage's first second");
    CHECK(ico_live_due(1500.0, -1.0, 0, 0), "the stage's first arm");
    CHECK(!ico_live_due(4000.0, 2500.0, 1, 1), "2.5 s after an arm, early");
    CHECK(ico_live_due(4500.0, 3000.0, 1, 1), "3 s after an arm, early");
    CHECK(!ico_live_due(20000.0, 3000.0, 1, 1), "3 s after an arm, late");
    CHECK(ico_live_due(40000.0, 30000.0, 1, 1), "30 s after an arm, late");
    CHECK(!ico_live_due(40000.0, 30000.0, 1, ICO_LIVE_PER_STAGE), "the stage's bound");
    CHECK(!ico_live_due(40000.0, 30000.0, ICO_LIVE_HELD, 0), "the held bound");
    /* a cutscene: not in its first second, then every 2 s, its own bound */
    CHECK(!ico_live_due_scene(500.0, -1.0, 0, 0), "in the cutscene's first second");
    CHECK(ico_live_due_scene(1500.0, -1.0, 0, 0), "the cutscene's first arm");
    CHECK(!ico_live_due_scene(20000.0, 1900.0, 1, 1), "1.9 s after an arm in a cutscene");
    CHECK(ico_live_due_scene(20000.0, 2000.0, 1, 1), "2 s after an arm in a cutscene");
    CHECK(!ico_live_due_scene(20000.0, 2000.0, 1, ICO_LIVE_PER_SCENE), "the cutscene's bound");
    CHECK(!ico_live_due_scene(20000.0, 2000.0, ICO_LIVE_HELD, 0), "the held bound in a cutscene");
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
}

int main(void)
{
    testLive();
    testStagePick();
    testPic();
    testSkip();
    testPick();
    testSchedule();
    testK();
    testQuantiles();
    testResults();
    if (fails) {
        printf("bench_plan_test: %d failures\n", fails);
        return 1;
    }
    printf("bench_plan_test: ok\n");
    return 0;
}
