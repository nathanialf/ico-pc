/* rd_turn_all_test.c: the pure parts of the present turned in one pass
 * (port/render/rd_turn_all.c, CPU only): the reasons in their order, a
 * 12.4 point turned for each quarter turn (the pixel table of rd_prerotate.c)
 * and its range, the gate's counts and verdicts, the 10 s line's text. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_turn_all.h"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

int main(void)
{
    /* the reasons: the scaled blit and the overlay are none; the others in order */
    RdTurnFoldPresent fp;
    memset(&fp, 0, sizeof(fp));
    fp.formatOk = true;
    fp.batches = 9;
    fp.oneToOne = false;
    CHECK(rd__turn_all_why(&fp, false, true) == RD_TA_FOLD);
    CHECK(rd__turn_all_why(&fp, false, false) == RD_TA_RANGE);
    CHECK(rd__turn_all_why(&fp, true, false) == RD_TA_GRID);
    fp.formatOk = false;
    CHECK(rd__turn_all_why(&fp, true, true) == RD_TA_FORMAT);
    fp.capture = true;
    CHECK(rd__turn_all_why(&fp, true, true) == RD_TA_CAPTURE);
    fp.scene = true;
    CHECK(rd__turn_all_why(&fp, true, true) == RD_TA_SCENE);
    fp.depth = true;
    CHECK(rd__turn_all_why(&fp, true, true) == RD_TA_DEPTH);
    fp.crt = true;
    CHECK(rd__turn_all_why(&fp, true, true) == RD_TA_CRT);
    for (int i = 0; i < RD_TA_COUNT; i++) {
        CHECK(strcmp(rd__turn_all_words(i), "?") != 0);
    }
    /* a pixel (x, y) of a 10 x 6 picture: its centre (x + 0.5, y + 0.5) in
       12.4 lands on the centre of the image's pixel by the table: 1
       (h - 1 - y, x), 2 (w - 1 - x, h - 1 - y), 3 (y, w - 1 - x) */
    for (uint32_t q = 0; q < 4; q++) {
        for (int32_t y = 0; y < 6; y++) {
            for (int32_t x = 0; x < 10; x++) {
                int32_t X, Y;
                CHECK(rd__turn_xy16(q, 10, 6, x * 16 + 8, y * 16 + 8, &X, &Y));
                const int32_t ex = q == 1 ? 5 - y : q == 2 ? 9 - x : q == 3 ? y : x;
                const int32_t ey = q == 1 ? x : q == 2 ? 5 - y : q == 3 ? 9 - x : y;
                CHECK(X == ex * 16 + 8 && Y == ey * 16 + 8);
            }
        }
    }
    /* the range: below the picture's far edge turns negative */
    int32_t X, Y;
    CHECK(!rd__turn_xy16(1, 10, 6, 0, 7 * 16, &X, &Y));
    CHECK(rd__turn_xy16(1, 10, 6, 0, 6 * 16, &X, &Y) && X == 0);
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    v[1].x = 10 * 16;
    v[1].y = 6 * 16;
    CHECK(rd__turn_all_range_ok(v, 2, 3, 10, 6));
    v[1].x = 11 * 16;
    CHECK(!rd__turn_all_range_ok(v, 2, 3, 10, 6));

    /* the gate: 100 x 100 */
    enum { W = 100, H = 100 };

    static uint8_t a[W * H * 4], b[W * H * 4];
    for (int i = 0; i < W * H * 4; i++) {
        a[i] = b[i] = (uint8_t)(i * 7);
    }
    RdTurnAllGate g;
    rd__turn_all_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(g.holds && g.differ == 0 && g.pixels == W * H);
    b[5 * W * 4 + 7 * 4] ^= 1; /* one level */
    rd__turn_all_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(g.holds && g.differ == 1 && g.wide == 0 && g.largest == 1);
    for (int y = 10; y < 40; y++) { /* a wide line one pixel across: 30 pixels */
        b[y * W * 4 + 50 * 4 + 1] ^= 0x40;
    }
    rd__turn_all_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(g.holds && g.wide == 30 && !g.block);
    b[20 * W * 4 + 51 * 4] ^= 0x40; /* a 2 x 2 wide block */
    b[21 * W * 4 + 51 * 4] ^= 0x40;
    rd__turn_all_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(!g.holds && g.block);
    memcpy(b, a, sizeof(b));
    for (int i = 0; i < 200; i++) { /* 200 pixels a level apart, scattered: past 128 */
        b[(i * 37 % (W * H)) * 4] ^= 1;
    }
    rd__turn_all_gate(a, W * 4, b, W * 4, W, H, &g);
    CHECK(!g.holds && g.wide == 0);
    /* the line */
    uint64_t why[RD_TA_COUNT];
    memset(why, 0, sizeof(why));
    why[RD_TA_CRT] = 2;
    char line[1024];
    (void)rd__turn_all_line_text(line, sizeof(line), 10, 4, 6, why, 3040, 1440);
    CHECK(strstr(line,
                 "window: turn all: 10 presents drawn turned in one pass (4 with the box "
                 "blit scaled, 6 with the overlay), 2 kept the turn pass (2 the CRT filter") !=
          NULL);
    CHECK(strstr(line, "10 full-window passes fewer (43.8 Mpx of 3040x1440") != NULL);
    printf("%s\n", line);
    if (failures) {
        printf("rd_turn_all: %d failures\n", failures);
        return 1;
    }
    printf("rd_turn_all: ok\n");
    return 0;
}
