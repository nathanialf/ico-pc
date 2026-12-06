/* rd_pass_order_test: the table of a picture's pieces in their order (port/render/rd_pass_order.h)
 * from synthetic timed replays: each piece's median over the replays, the like pieces of one
 * replay kept apart by their occurrence, a piece some replays lack, the order by mean place, the
 * bytes a piece asked for and the line's words; a broken median or a merged occurrence fails. */
#include <stdio.h>
#include <string.h>

#include "rd_pass_order.h"

static int s_fail;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

static int near(double a, double b)
{
    return a - b < 1e-6 && b - a < 1e-6;
}

static RdPerfPass piece(int kind, int target, int list, int post, int w, int h, double ms)
{
    RdPerfPass p;
    memset(&p, 0, sizeof(p));
    p.kind = (uint8_t)kind;
    p.target = (uint8_t)target;
    p.list = (int8_t)list;
    p.post = (int8_t)post;
    p.w = (uint16_t)w;
    p.h = (uint16_t)h;
    p.gpuUs = (float)(ms * 1000.0);
    p.draws = 10;
    return p;
}

int main(void)
{
    static RdPassOrder o;
    rd_pass_order_reset(&o);
    /* three replays: uploads, list 0 on SCENE (17,104 KB colour stored), two glow passes on
       WORK0 of one size, (in the second replay only) a DATE snapshot, the present */
    const double l0[3] = {7.0, 9.0, 8.0}, g1[3] = {0.4, 0.5, 0.6}, g2[3] = {1.0, 1.2, 1.1};
    for (int r = 0; r < 3; r++) {
        RdPerfPass p[6];
        uint32_t n = 0;
        p[n++] = piece(RD_PERF_PASS_UPLOAD, RD_PERF_TARGET_NONE, -1, -1, 0, 0, 0.1);
        p[n] = piece(RD_PERF_PASS_RENDER, RD_TARGET_SCENE, 0, -1, 3042, 1440, l0[r]);
        p[n++].colorStoreKB = 17104;
        if (r == 1) {
            p[n++] = piece(RD_PERF_PASS_DATE, RD_TARGET_SCENE, 3, -1, 3042, 1440, 0.3);
        }
        p[n++] = piece(RD_PERF_PASS_RENDER, RD_TARGET_WORK0, 7, RD_PERF_POST_GLOW, 408, 128, g1[r]);
        p[n++] = piece(RD_PERF_PASS_RENDER, RD_TARGET_WORK0, 7, RD_PERF_POST_GLOW, 408, 128, g2[r]);
        p[n++] = piece(RD_PERF_PASS_PRESENT, RD_PERF_TARGET_WINDOW, -1, -1, 3040, 1440, 1.0);
        rd_pass_order_add(&o, p, n, 20.0 + r);
    }
    CHECK(o.replays == 3);
    CHECK(o.count == 6); /* uploads, list 0, snapshot, glow #0, glow #1, present */
    uint32_t idx[RD_PASS_ORDER_MAX];
    const uint32_t c = rd_pass_order_sorted(&o, idx, RD_PASS_ORDER_MAX);
    CHECK(c == 6);
    /* the order: uploads, list 0, snapshot (place 2), glow #0, glow #1, present */
    CHECK(o.e[idx[0]].kind == RD_PERF_PASS_UPLOAD);
    CHECK(o.e[idx[1]].kind == RD_PERF_PASS_RENDER && o.e[idx[1]].list == 0);
    CHECK(o.e[idx[2]].kind == RD_PERF_PASS_DATE && o.e[idx[2]].seen == 1);
    CHECK(o.e[idx[3]].nth == 0 && o.e[idx[4]].nth == 1 && o.e[idx[3]].target == RD_TARGET_WORK0);
    CHECK(o.e[idx[5]].kind == RD_PERF_PASS_PRESENT);
    /* medians: list 0 8.0, glow #0 0.5, glow #1 1.1 (not merged into one entry of 6) */
    CHECK(near(rd_pass_order_median(o.e[idx[1]].ms, o.e[idx[1]].nms), 8.0));
    CHECK(near(rd_pass_order_median(o.e[idx[3]].ms, o.e[idx[3]].nms), 0.5));
    CHECK(near(rd_pass_order_median(o.e[idx[4]].ms, o.e[idx[4]].nms), 1.1));
    CHECK(o.e[idx[3]].nms == 3 && o.e[idx[4]].nms == 3);
    /* an even count's median is the middle two's mean */
    const float ev[4] = {4.0f, 1.0f, 3.0f, 2.0f};
    CHECK(near(rd_pass_order_median(ev, 4), 2.5));
    CHECK(near(rd_pass_order_median(ev, 0), 0.0));
    static char buf[4096];
    const int len = rd_pass_order_text(&o, buf, sizeof(buf));
    printf("%s\n", buf);
    CHECK(len > 0 && (size_t)len == strlen(buf));
    CHECK(strstr(buf, "3 timed replays, the span's median 21.00 ms") != NULL);
    CHECK(strstr(buf, " 2 list 0 SCENE 3042x1440 8.00 (38 %) 10 draws c 0.0/16.7 d 0.0/0.0 "
                      "clr 0.0;") != NULL);
    CHECK(strstr(buf, " 3 DATE snapshot SCENE 3042x1440 0.30 (1 %) 10 draws in 1 of 3;") != NULL);
    CHECK(strstr(buf, " 4 glow WORK0 408x128 0.50 (2 %)") != NULL);
    CHECK(strstr(buf, " 5 glow WORK0 408x128 1.10 (5 %)") != NULL);
    /* the medians summed: 0.1 + 8.0 + 0.3/3 + 0.5 + 1.1 + 1.0 = 10.8 */
    CHECK(strstr(buf, "the medians summed 10.80 ms") != NULL);
    /* a short buffer ends with "..." */
    char small[64];
    const int sl = rd_pass_order_text(&o, small, sizeof(small));
    CHECK(sl == 63 && strcmp(small + 60, "...") == 0);
    /* the VU pre-pass's two passes a replay with the record's rows changing from replay to
       replay (pass V 11, 15, 7 rows; pass T 30, 44, 30): two rows, not one a size (the lamps
       scene's two passes showed as 13 rows each "in K of N"), the rows given as a range, the
       medians each pass's own; a DATE snapshot's area likewise one row */
    rd_pass_order_reset(&o);
    const int vr[3] = {11, 15, 7}, tr[3] = {30, 44, 30}, dh[3] = {737, 711, 737};
    const double vm[3] = {0.13, 0.15, 0.07}, tm[3] = {0.63, 0.80, 0.60};
    for (int r = 0; r < 3; r++) {
        RdPerfPass p[4];
        p[0] = piece(RD_PERF_PASS_PREPASS, RD_PERF_TARGET_RECORD, -1, -1, 1024, vr[r], vm[r]);
        p[1] = piece(RD_PERF_PASS_PREPASS, RD_PERF_TARGET_RECORD, -1, -1, 1024, tr[r], tm[r]);
        p[2] = piece(RD_PERF_PASS_RENDER, RD_TARGET_SCENE, 0, -1, 3042, 1440, 8.0);
        p[3] = piece(RD_PERF_PASS_DATE, RD_TARGET_SCENE, 3, -1, 799, dh[r], 0.09);
        rd_pass_order_add(&o, p, 4, 20.0);
    }
    CHECK(rd_pass_order_size_free(RD_PERF_PASS_PREPASS, RD_PERF_TARGET_RECORD));
    CHECK(!rd_pass_order_size_free(RD_PERF_PASS_RENDER, RD_TARGET_SCENE));
    CHECK(o.count == 4); /* pass V, pass T, list 0, the snapshot: not 3 + 2 + 1 + 2 */
    CHECK(o.e[0].seen == 3 && o.e[1].seen == 3 && o.e[0].nth == 0 && o.e[1].nth == 1);
    CHECK(o.e[0].h == 7 && o.e[0].hMax == 15 && o.e[1].h == 30 && o.e[1].hMax == 44);
    CHECK(near(rd_pass_order_median(o.e[0].ms, o.e[0].nms), 0.13));
    CHECK(near(rd_pass_order_median(o.e[1].ms, o.e[1].nms), 0.63));
    rd_pass_order_text(&o, buf, sizeof(buf));
    printf("%s\n", buf);
    CHECK(strstr(buf, " 1 VU pre-pass record 1024x7-15 0.13 (1 %) 10 draws;") != NULL);
    CHECK(strstr(buf, " 2 VU pre-pass record 1024x30-44 0.63 (3 %) 10 draws;") != NULL);
    CHECK(strstr(buf, "SCENE 799x711-737 0.09") != NULL);
    CHECK(strstr(buf, " in ") == NULL); /* every piece in every replay */
    /* the sabotage twin: a size-keyed list 0 still splits by size (a full pass of another size
       is another piece) */
    rd_pass_order_reset(&o);
    for (int r = 0; r < 2; r++) {
        const RdPerfPass q =
            piece(RD_PERF_PASS_RENDER, RD_TARGET_SCENE, 0, -1, 3042, 1440 - r, 8.0);
        rd_pass_order_add(&o, &q, 1, 20.0);
    }
    CHECK(o.count == 2);
    /* nothing timed */
    rd_pass_order_reset(&o);
    rd_pass_order_text(&o, buf, sizeof(buf));
    CHECK(strcmp(buf, "no replay timed piece by piece") == 0);
    if (s_fail) {
        printf("rd_pass_order_test: %d failures\n", s_fail);
        return 1;
    }
    printf("rd_pass_order_test: ok\n");
    return 0;
}
