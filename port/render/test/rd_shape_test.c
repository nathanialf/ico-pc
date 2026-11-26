/* rd_shape_test.c: the draw shape audit's pure part (port/render/rd_shape.c),
 * with the shapes of issue 179's v0.11.16 start (build-host/tmp/v01117/
 * handbacks/ROOT179.md, its table "What separates the frames that died"):
 *
 *   own test    the index compaction's own start-up test: one merged
 *               compacted draw a pass, first index 0, values from 0: its
 *               coverage line says it drew no pass with 2 or more, no
 *               first index or smallest value off a multiple of 4, no draw
 *               of fillers alone
 *   twins       the twins' test with the compaction on (replay 28's okA):
 *               seven compacted draws in one pass at 0, 15, 30 .. 90 (five
 *               not a multiple of 4: 60 is), two of them fillers alone once
 *               read back; twin draw passes
 *   play        play's frames: several draws a pass, three in four
 *               misaligned, fillers alone; the 10 s line names the classes
 *               play drew that no start-up test drew, and none once a test
 *               drew them all
 *   ring        the last RD_SHAPE_RING render passes kept, oldest dropped,
 *               a pass's line word for word
 *   fillers     rd_shape_cmp_fillers over counts texels: a call all of
 *               whose workgroups keep nothing is counted, one keeping a
 *               triangle is not, calls past the texels are not read
 *   other       replays of frames numbered 0 outside a named test are in
 *               no tally and end no test: its line comes when play or
 *               another test begins, once
 *   cut         every text cut at its buffer, NUL-ended
 * CPU only. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_shape.h"

static int s_fail;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "rd_shape_test: %s:%d: %s\n", __FILE__, __LINE__, #c);                 \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

static RdShape s_s;

static void fillersTest(void)
{
    /* three calls of 2, 1 and 1 workgroups; texels x drop, y outside, z kept */
    const uint32_t tex[4][4] = {{10, 54, 0, 1}, {0, 64, 0, 1}, {3, 0, 61, 0}, {64, 0, 0, 0}};
    const uint32_t groups[4] = {2, 1, 1, 5};
    uint32_t read = 0;
    CHECK(rd_shape_cmp_fillers(&tex[0][0], 4, groups, 3, &read) == 2u && read == 3u);
    /* the fourth call's 5 texels are past the 4 read back */
    CHECK(rd_shape_cmp_fillers(&tex[0][0], 4, groups, 4, &read) == 2u && read == 3u);
    CHECK(rd_shape_cmp_fillers(&tex[0][0], 1, groups, 3, &read) == 0u && read == 0u);
}

/* the own test: frames numbered 0 under the pre-pass record's test name */
static void ownTest(char *line, size_t cap)
{
    CHECK(!rd_shape_begin(&s_s, 0, "the VU pre-pass record's", line, cap));
    for (uint32_t r = 10; r < 16; r++) {
        CHECK(!rd_shape_begin(&s_s, 0, "the VU pre-pass record's", line, cap));
        rd_shape_draw(&s_s, RD_SHAPE_CMP, r, 0, 100u + r, 0, 0u, 96768u, 0u, 131035u);
        rd_shape_fillers(&s_s, r, 4, 0);
    }
}

static void twinsTest(char *line, size_t cap)
{
    /* the own test's line when the twins' replays begin */
    CHECK(rd_shape_begin(&s_s, 0, "the discard-free twins'", line, cap));
    CHECK(strstr(line, "shape coverage: the VU pre-pass record's start-up test: drew 6 render "
                       "passes; compacted 6 draws (0 passes with 2 or more, 0 with a first index "
                       "and 0 with a smallest value not a multiple of 4, 0 of 24 planned draws "
                       "read back all fillers); twins 0 draw passes; zero-area cull 0 draws; "
                       "play so far: 0 render passes") == line);
    CHECK(strstr(line, "play has drawn what this test did not") == NULL);
    for (uint32_t k = 0; k < 7; k++) {
        rd_shape_draw(&s_s, RD_SHAPE_CMP, 28, 0, 500, 0, 15u * k, 15u, 15u * k, 15u * k + 14u);
        rd_shape_draw(&s_s, RD_SHAPE_TWIN, 28, 0, 500, 0, 0, 0, 0, 0);
    }
    rd_shape_fillers(&s_s, 28, 7, 2);
}

static void playTest(char *line, size_t cap)
{
    CHECK(rd_shape_begin(&s_s, 1, NULL, line, cap)); /* the twins' line */
    CHECK(strstr(line, "the discard-free twins' start-up test: drew 1 render passes; compacted 7 "
                       "draws (1 passes with 2 or more, 5 with a first index and 5 with a "
                       "smallest value not a multiple of 4, 2 of 7 planned draws read back all "
                       "fillers); twins 7 draw passes") != NULL);
    CHECK(!rd_shape_begin(&s_s, 2, NULL, line, cap)); /* play to play: no line */
    /* two passes of four draws, three misaligned each, one fillers alone */
    for (uint32_t p = 0; p < 2; p++) {
        for (uint32_t k = 0; k < 4; k++) {
            const uint32_t at = 4u * k + (k ? 1u : 0u);
            rd_shape_draw(&s_s, RD_SHAPE_CMP, 40, 2, 900u + p, 1, at, 30u, at, at + 29u);
        }
        rd_shape_draw(&s_s, RD_SHAPE_ZERO, 40, 2, 900u + p, 2, 0, 0, 0, 0);
    }
    rd_shape_fillers(&s_s, 40, 8, 1);
    rd_shape_fillers(&s_s, 999, 8, 8); /* a replay not remembered: nothing */
    CHECK(s_s.play.passes == 2u && s_s.play.draws[RD_SHAPE_CMP] == 8u && s_s.play.multi == 2u);
    CHECK(s_s.play.first == 6u && s_s.play.low == 6u && s_s.play.fillers == 1u);
    CHECK(rd_shape_kinds(&s_s.play) ==
          (unsigned)(RD_SHAPE_K_CMP | RD_SHAPE_K_MULTI | RD_SHAPE_K_FIRST | RD_SHAPE_K_LOW |
                     RD_SHAPE_K_FILLER | RD_SHAPE_K_ZERO));
    char out[1200];
    CHECK(rd_shape_block_text(&s_s, out, sizeof out) > 0);
    CHECK(strcmp(out,
                 "window: optional paths' draw shapes in the block: 2 render passes; "
                 "compacted 8 draws (2 passes with 2 or more, 6 with a first index and 6 "
                 "with a smallest value not a multiple of 4, 1 of 8 planned draws read back "
                 "all fillers); twins 0 draw passes; zero-area cull 2 draws; play has drawn "
                 "what no start-up test drew: draws of entries the zero-area cull marks") == 0);
    /* the block is emptied; nothing drawn since: no line */
    CHECK(rd_shape_block_text(&s_s, out, sizeof out) == 0 && out[0] == '\0');
}

static void ringTest(void)
{
    const RdShapePass *last = &s_s.ring[(s_s.ringN - 1) % RD_SHAPE_RING];
    char out[600];
    (void)rd_shape_pass_text(last, out, sizeof out);
    CHECK(strcmp(out, "replay 40, frame 2, pass 901, lists 1,2: compacted 4 (first index from 0, "
                      "values 0..42, 3 first and 3 smallest not a multiple of 4), twins 0, "
                      "zero-area cull 1") == 0);
    const RdShapePass *tw = &s_s.ring[(s_s.ringN - 3) % RD_SHAPE_RING];
    (void)rd_shape_pass_text(tw, out, sizeof out);
    CHECK(strstr(out, "replay 28, frame 0, in the discard-free twins', pass 500, lists 0: "
                      "compacted 7 (first index from 0, values 0..104") == out);
    for (uint32_t i = 0; i < RD_SHAPE_RING + 5u; i++) {
        rd_shape_draw(&s_s, RD_SHAPE_TWIN, 50, 3, 2000u + i, -1, 0, 0, 0, 0);
    }
    const RdShapePass *oldest = &s_s.ring[(s_s.ringN - RD_SHAPE_RING) % RD_SHAPE_RING];
    CHECK(oldest->seq == 2005u);
    (void)rd_shape_pass_text(oldest, out, sizeof out);
    CHECK(strcmp(out, "replay 50, frame 3, pass 2005, lists none: compacted 0, twins 1, "
                      "zero-area cull 0") == 0);
}

static void otherTest(char *line, size_t cap)
{
    const RdShapeTally before = s_s.play;
    CHECK(!rd_shape_begin(&s_s, 0, NULL, line, cap)); /* from play: no test ended */
    rd_shape_draw(&s_s, RD_SHAPE_CMP, 60, 0, 3000, 0, 1, 3, 1, 3);
    CHECK(memcmp(&before, &s_s.play, sizeof before) == 0);
    /* a test drawing every class: nothing uncovered afterwards */
    CHECK(!rd_shape_begin(&s_s, 0, "the zero-area cull's", line, cap));
    rd_shape_draw(&s_s, RD_SHAPE_ZERO, 61, 0, 3001, 0, 0, 0, 0, 0);
    /* another check's replay between: the test's line is still owed */
    CHECK(!rd_shape_begin(&s_s, 0, NULL, line, cap));
    rd_shape_draw(&s_s, RD_SHAPE_ZERO, 62, 0, 3002, 0, 0, 0, 0, 0); /* other: in no tally */
    CHECK(!rd_shape_begin(&s_s, 0, "the zero-area cull's", line, cap));
    CHECK(rd_shape_begin(&s_s, 5, NULL, line, cap));
    CHECK(strstr(line, "the zero-area cull's start-up test: drew 1 render passes") != NULL);
    /* play drew compacted shapes this test did not */
    CHECK(strstr(line, "; play has drawn what this test did not: compacted draws, two or more "
                       "compacted draws in one render pass") != NULL);
    rd_shape_draw(&s_s, RD_SHAPE_ZERO, 63, 5, 3003, 0, 0, 0, 0, 0);
    char out[1200];
    CHECK(rd_shape_block_text(&s_s, out, sizeof out) > 0);
    CHECK(strstr(out, "play has drawn what no start-up test drew: nothing") != NULL);
}

static void cutTest(void)
{
    char small[24];
    RdShapeTally t;
    memset(&t, 0, sizeof t);
    CHECK(rd_shape_tally_text(&t, small, sizeof small) == sizeof small - 1u);
    CHECK(strlen(small) == sizeof small - 1u);
    CHECK(rd_shape_kinds_text(0u, small, sizeof small) == 7u && strcmp(small, "nothing") == 0);
    CHECK(rd_shape_kinds_text(RD_SHAPE_K_FIRST, small, sizeof small) == sizeof small - 1u);
    char tiny[10];
    CHECK(!rd_shape_begin(&s_s, 0, "x", tiny, sizeof tiny));
    CHECK(rd_shape_begin(&s_s, 1, NULL, tiny, sizeof tiny) && strlen(tiny) == sizeof tiny - 1u);
}

int main(void)
{
    char line[1400];
    rd_shape_reset(&s_s);
    fillersTest();
    ownTest(line, sizeof line);
    twinsTest(line, sizeof line);
    playTest(line, sizeof line);
    ringTest();
    otherTest(line, sizeof line);
    cutTest();
    if (s_fail) {
        fprintf(stderr, "rd_shape_test: %d failed\n", s_fail);
        return 1;
    }
    printf("rd_shape_test: all passed (own test, twins, play, ring, fillers, other, cut)\n");
    return 0;
}
